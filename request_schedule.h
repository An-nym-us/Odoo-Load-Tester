#pragma once
#include <string>
#include <vector>
#include <map>
#include <atomic>
#include <mutex>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include "json.h"
#include "http_client.h"
#include "requests.h"
using namespace std;
using json = nlohmann::json;




static void LaszyAppendLog(string Line)
{

	const char* path = "logtest.txt";
	std::ofstream out(path, std::ios::app);
	out << Line << "\n";
}

class RequestSchedule
{
public:
	explicit RequestSchedule(vector<RequestEntry> EntriesIn)
		: Entries(move(EntriesIn))
	{
		BuildCycle();
	}

	const RequestEntry& Next()
	{
		size_t Idx = Cursor.fetch_add(1, memory_order_relaxed) % Cycle.size();
		return Entries[Cycle[Idx]];
	}

	size_t EntryCount() const 
	{
		return Entries.size();
	}

	RequestEntry& EntryAt(size_t i)
	{
		return Entries.at(i);
	}

private:
	vector<RequestEntry> Entries;
	vector<size_t> Cycle;
	atomic<size_t> Cursor{ 0 };

	void BuildCycle()
	{
		Cycle.clear();
		if (Entries.empty())
		{
			return;
		}

		double TotalWeight = 0.0;

		for (const auto& E : Entries)
		{
			TotalWeight += max(E.Weight, 0.0);
		}


		if (TotalWeight <= 0.0)
		{
			// Degenerate: fall back to equal weight round-robin.
			for (size_t i = 0; i < Entries.size(); ++i)
			{
				Cycle.push_back(i);
			}
			return;
		}


		const size_t CycleLenth = max<size_t>(100, Entries.size() * 10);

		vector<double> Accum(Entries.size(), 0.0);
		
		for (size_t Step = 0; Step < CycleLenth; ++Step)
		{
			size_t Best = 0;
			double BestDeficit = numeric_limits<double>::lowest();
			for (size_t i = 0; i < Entries.size(); ++i)
			{
				//TotalWeight = TotalWeight ? TotalWeight : 1.0;

				double FairShare = (Entries.at(i).Weight / TotalWeight)* (double)(Step + 1);
				double Deficit = FairShare - Accum.at(i);
				if (Deficit > BestDeficit)
				{
					BestDeficit = Deficit;
					Best = i;
				}
			}

			Accum.at(Best) += 1;
			Cycle.push_back(Best);
		}
	}


};

// ---- Stats ----

struct EndpointStats
{
	atomic<uint64_t> Requests{ 0 };
	atomic<uint64_t> Successes{ 0 };
	atomic<uint64_t> Timeouts{ 0 };
	atomic<uint64_t> Failures{ 0 };
	mutex LatenciesMutex;
	vector<double> Latencies_ms; // guarded by LatenciesMutex; used for percentiles
};

class StatsCollector
{
public:
	explicit StatsCollector(const vector<RequestEntry>& Entries)
	{
		for (auto& E : Entries)
			PerEndpoint[E.Name]; // default-construct
	}

	void Record(const string& Name, const HttpResult& Result)
	{
		auto& S = PerEndpoint[Name];
		S.Requests.fetch_add(1, memory_order_relaxed);
		RequestsThisSecond.fetch_add(1, memory_order_relaxed);

		if (Result.Success) S.Successes.fetch_add(1, memory_order_relaxed);
		if (Result.Timeout) S.Timeouts.fetch_add(1, memory_order_relaxed);
		if (!Result.Success && !Result.Timeout) S.Failures.fetch_add(1, memory_order_relaxed);

		lock_guard<mutex> Lock(S.LatenciesMutex);
		S.Latencies_ms.push_back(Result.Latency_ms);

		if (!Result.Success)
		{
			LaszyAppendLog(Result.Body);
		}
		else
		{
			try
			{
				// Convert the string response body into a JSON object
				const json payload = json::parse(Result.Body);

				// Check if Odoo returned an error, or if the expected "result" is missing
				if (payload.contains("error") || !payload.contains("result"))
				{
					S.Failures.fetch_add(1, memory_order_relaxed);
				}
			}
			catch (const json::parse_error& e)
			{
				// If the response wasn't even valid JSON, count it as a failure
				S.Failures.fetch_add(1, memory_order_relaxed);
			}
		}

	}

	// Prints a console summary: per-endpoint counts + p50/p95/p99, plus overall totals.
	void PrintSummary(double WallClockSeconds)
	{
		uint64_t TotalRequests = 0, TotalSuccesses = 0, TotalTimeouts = 0, TotalFailures = 0;

		printf("\n==================== Load Test Summary ====================\n");
		for (auto& [Name, S] : PerEndpoint)
		{
			uint64_t Req = S.Requests.load();
			uint64_t Ok = S.Successes.load();
			uint64_t TO = S.Timeouts.load();
			uint64_t Fail = S.Failures.load();

			TotalRequests += Req;
			TotalSuccesses += Ok;
			TotalTimeouts += TO;
			TotalFailures += Fail;

			vector<double> Sorted;
			{
				lock_guard<mutex> Lock(S.LatenciesMutex);
				Sorted = S.Latencies_ms;
			}
			sort(Sorted.begin(), Sorted.end());

			double P50 = Percentile(Sorted, 0.50);
			double P95 = Percentile(Sorted, 0.95);
			double P99 = Percentile(Sorted, 0.99);

			printf("[%s]\n", Name.c_str());
			printf("  Requests: %llu  Success: %llu  Timeouts: %llu  Failures: %llu\n",
				(unsigned long long)Req, (unsigned long long)Ok, (unsigned long long)TO, (unsigned long long)Fail);
			printf("  Latency ms  p50=%.1f  p95=%.1f  p99=%.1f\n", P50, P95, P99);
		}

		double ActualRPS = (WallClockSeconds > 0.0) ? (double)TotalRequests / WallClockSeconds : 0.0;

		printf("-------------------------------------------------------------\n");
		printf("TOTAL  Requests: %llu  Success: %llu  Timeouts: %llu  Failures: %llu\n",
			(unsigned long long)TotalRequests, (unsigned long long)TotalSuccesses,
			(unsigned long long)TotalTimeouts, (unsigned long long)TotalFailures);
		printf("Wall clock: %.2fs   Achieved RPS: %.2f\n", WallClockSeconds, ActualRPS);
		printf("==============================================================\n");
	}

public:
	atomic<uint64_t> RequestsThisSecond{ 0 };

private:
	// Note: iteration order of std::map is sorted by key, giving stable, repeatable output.
	map<string, EndpointStats> PerEndpoint;


	static double Percentile(const vector<double>& Sorted, double P)
	{
		if (Sorted.empty())
			return 0.0;
		double Rank = P * (double)(Sorted.size() - 1);
		size_t Lo = (size_t)floor(Rank);
		size_t Hi = (size_t)ceil(Rank);
		if (Lo == Hi)
			return Sorted[Lo];
		double Frac = Rank - (double)Lo;
		return Sorted[Lo] + (Sorted[Hi] - Sorted[Lo]) * Frac;
	}
};