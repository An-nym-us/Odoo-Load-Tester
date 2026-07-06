

// Odoo Load Tester.cpp : This file contains the 'main' function.
// Program execution begins and ends there.
//
#include "json.h"
#include <fstream>
#include <iostream>
#include <thread>
#include <atomic>
#include <chrono>
#include "token_bucket.h"
#include "http_client.h"
#include "request_schedule.h"

using json = nlohmann::json;

// Default values
struct LoadTesterConfig
{
	double TargetRPS = 200.0;   // steady-state target requests/sec once ramped up
	double StartRPS = 1.0;     // rate at t=0
	double Duration_s = 60.0;  // total run time, seconds
	double RampUp_s = 10.0;    // seconds to linearly ramp StartRPS -> TargetRPS
	double Burst_Capacity = 10.0; // token bucket capacity (allowed burst above steady rate)
	int Threads = 8;
};

// Everything a worker thread needs that is shared/read-only across threads.
struct SharedContext
{
	wstring Host;
	INTERNET_PORT Port;
	bool UseSSL;
	wstring SessionCookieHeader; // e.g. L"Cookie: session_id=...\r\n" (optional, built after login)

	TokenBucket* Bucket;
	RequestSchedule* Schedule;
	StatsCollector* Stats;

	atomic<bool>* StopFlag;
};

void StartRealTimeRPS(StatsCollector* Stats, const LoadTesterConfig Config, std::chrono::steady_clock::time_point Start)
{
	thread([Stats, Config, Start]() {
		while (true) {
			this_thread::sleep_for(chrono::milliseconds(500));

			uint64_t Count = Stats->RequestsThisSecond.exchange(0);
			double RPS = Count * 2; // because 500ms window

			// Time math
			auto now = chrono::steady_clock::now();
			double elapsed = chrono::duration<double>(now - Start).count();
			double remaining = max(0.0, Config.Duration_s - elapsed);
			double pct = min(1.0, elapsed / Config.Duration_s);

			// Build progress bar
			const int barWidth = 40;
			int filled = (int)(pct * barWidth);

			std::string bar;
			bar.reserve(barWidth);
			bar.append(filled, '=');
			bar.append(barWidth - filled, ' ');

			// Print everything on one line
			cout << "Target RPS: " << Config.TargetRPS << endl;
			cout << "Ramp-up (sec): " << Config.RampUp_s << endl;
			cout << "Thread/workers: " << Config.Threads << endl;
			cout
				<< "\r[" << bar << "] "
				<< std::setw(6) << (int)(pct * 100) << "%  "
				<< "RPS: " << std::setw(6) << (int)RPS << "  "
				<< "Time left: " << std::setw(6) << (int)remaining << "s"
				<< std::flush;

			if (remaining <= 0)
				break;
		}
		}).detach();
}


class LoadTester
{
public:
	LoadTester(LoadTesterConfig InConfig, RequestSchedule& InSchedule, StatsCollector& InStats,
		wstring Host, INTERNET_PORT Port, bool UseSSL, wstring ExtraHeaders = L"")
		: Config(InConfig)
		, Schedule(InSchedule)
		, Stats(InStats)
		, Host(move(Host))
		, Port(Port)
		, UseSSL(UseSSL)
		, ExtraHeaders(move(ExtraHeaders))
		, Bucket(Config.StartRPS, Config.Burst_Capacity)
	{
	}

	void Run()
	{
		Bucket.StartRampUp(Config.TargetRPS, Config.RampUp_s);
		StopFlag.store(false);

		vector<thread> Workers;
		Workers.reserve(Config.Threads);

		auto RunStart = chrono::steady_clock::now();

		for (int i = 0; i < Config.Threads; ++i)
		{
			Workers.emplace_back([this] { Worker(); });
		}

		// Duration timer: signal workers to stop once Duration_s has elapsed.
		this_thread::sleep_for(chrono::duration<double>(Config.Duration_s));
		StopFlag.store(true);

		for (auto& T : Workers)
			T.join();

		double WallClock_s = chrono::duration<double>(chrono::steady_clock::now() - RunStart).count();
		Stats.PrintSummary(WallClock_s);
	}


private:
	LoadTesterConfig Config;
	RequestSchedule& Schedule;
	StatsCollector& Stats;

	wstring Host;
	INTERNET_PORT Port;
	bool UseSSL;
	wstring ExtraHeaders;

	TokenBucket Bucket;
	atomic<bool> StopFlag{ false };

	void Worker()
	{
		// Each thread owns its own HttpClient (WinHTTP connect handle is not
		// meant to be shared/hit concurrently from multiple threads).
		HttpClient Client(Host, Port, UseSSL);

		while (!StopFlag.load(memory_order_relaxed))
		{
			Bucket.Acquire(); // blocks until allowed to send, honoring ramp-up rate

			const RequestEntry& Entry = Schedule.Next();
			HttpResult Result = Entry.Fn(Client);

			Stats.Record(Entry.Name, Result);
		}
	}



};

// Performs an Odoo JSON-RPC login and returns the session cookie header line
// (e.g. L"Cookie: session_id=xxx\r\n"), or empty wstring on failure.
static wstring LoginAndGetSessionCookie(HttpClient& Client, const string& Db, const string& Username, const string& Password)
{
	json Payload = {
		{"jsonrpc", "2.0"},
		{"params", {
			{"db", Db},
			{"login", Username},
			{"password", Password}
		}}
	};

	HttpResult Result = Client.Post(L"/web/session/authenticate", Payload.dump());

	std::cout << "Login Status: " << Result.StatusCode << "\n";
	if (!Result.Success)
	{
		std::cout << "Login Error: " << Result.Error << "\n";
		return L"";
	}

	// NOTE: WinHTTP normally auto-attaches cookies via WINHTTP_OPTION_... /
	// automatic cookie handling per-connect-handle is NOT automatic in raw
	// WinHTTP the way it is in a browser. Since each worker thread uses its
	// OWN HttpClient/connect handle, the simplest robust approach is: extract
	// the Set-Cookie session_id here, and pass it explicitly as a header to
	// every worker's requests. Parsing of the actual Set-Cookie header would
	// need HttpClient to expose response headers (Result currently only
	// exposes the body) -- see the TODO note left in HttpResult usage below.
	//
	// For now this returns empty and relies on Odoo allowing the calls you
	// route through RequestEntry to embed whatever auth they need themselves
	// (e.g. an API key header, or db/login/password directly in each RPC
	// payload where the endpoint supports it).
	return L"";
}

int main()
{
	std::wstring Host = L"scalableodooinstances.duckdns.org";
	INTERNET_PORT Port = 443;
	bool UseSSL = true;

	std::string Db = "odooV19";
	std::string Username = "admin";
	std::string Password = "admin";

	// One-off login just to confirm credentials work / measure baseline latency.
	{
		HttpClient ProbeClient(Host, Port, UseSSL);
		LoginAndGetSessionCookie(ProbeClient, Db, Username, Password);
	}

	// ---- Define the weighted pool of requests the load test will fire ----
	// Add as many RequestEntry as you like; Weight is relative (need not sum to 100).
	vector<RequestEntry> Entries;

	Entries.push_back(RequestEntry{
		"authenticate",
		1.0, // weight
		[Db, Username, Password](HttpClient& Client) -> HttpResult
		{
			json Payload = {
				{"jsonrpc", "2.0"},
				{"params", {
					{"db", Db},
					{"login", Username},
					{"password", Password}
				}}
			};
			return Client.Post(L"/web/session/authenticate", Payload.dump());
		}
		});

	Entries.push_back(RequestEntry{
		"read_res_partner",
		3.0, // weight - fires 3x as often as "authenticate"
		[](HttpClient& Client) -> HttpResult
		{
			json Payload = {
				{"jsonrpc", "2.0"},
				{"method", "call"},
				{"params", {
					{"model", "res.partner"},
					{"method", "search_read"},
					{"args", json::array({ json::array(), json::array({"id", "name"}) })},
					{"kwargs", { {"limit", 10} }}
				}}
			};
			return Client.Post(L"/web/dataset/call_kw", Payload.dump());
		}
		});

	LoadTesterConfig Config;
	Config.TargetRPS = 20.0;
	Config.StartRPS = 1.0;
	Config.RampUp_s = 10.0;
	Config.Duration_s = 60.0;
	Config.Burst_Capacity = 10.0;
	Config.Threads = 8;

	RequestSchedule Schedule(Entries);
	StatsCollector Stats(Entries);
	StartRealTimeRPS(&Stats, Config, chrono::steady_clock::now());



	LoadTester Tester(Config, Schedule, Stats, Host, Port, UseSSL);
	Tester.Run();

	return 0;
}
