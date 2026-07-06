#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif // !WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <winhttp.h>

#pragma comment(lib, "winhttp.lib")

#include <string>
#include <vector>
#include <algorithm>

#pragma comment(lib, "ws2_32.lib")

using namespace std;

struct HttpResult
{
	bool Success = false;
	bool Timeout = false;
	short StatusCode = 0;
	string Body = string();
	string Error = string();
	double Latency_ms = 0.0;
};

inline wstring UTF8ToWide(const string& InputString)
{
	if (InputString.empty())
	{
		return {};
	}

	int n = MultiByteToWideChar(CP_UTF8, 0, InputString.data(), (int)InputString.size(), nullptr, 0);
	wstring W_String(n, 0);
	
	MultiByteToWideChar(CP_UTF8, 0, InputString.data(), (int)InputString.size(), W_String.data(), n);

	return W_String;
}

class HttpClient
{
public:
	HttpClient(const wstring& Host, INTERNET_PORT port, bool UseSSL, int ConnectionTimeout_ms = 5000, int IO_Timeout_ms = 15000)
		:	Host(Host), 
			Port(Port), 
			UseSSL(UseSSL), 
			ConnectionTimeout_ms(ConnectionTimeout_ms), 
			IO_Timeout_ms(IO_Timeout_ms) {
		Connect();
	};

	~HttpClient()
	{
		if (HostConnect)
			WinHttpCloseHandle(HostConnect);
		if (HostSession)
			WinHttpCloseHandle(HostSession);
	}

	// non-copyable
	HttpClient(const HttpClient&) = delete;
	HttpClient& operator=(const HttpClient&) = delete;

	bool IsConnected() const
	{
		return HostConnect && HostSession;
	}

	// Extra headers as raw "Key: Value\r\n" lines (optional)
	HttpResult Post(const wstring& Path, const string& JSONBody,
		const wstring& ExtraHeaders = L"") {
		return Request(L"POST", Path, &JSONBody, ExtraHeaders);
	}

	HttpResult Get(const wstring& Path, const wstring& ExtraHeaders = L"") {
		return Request(L"GET", Path, nullptr, ExtraHeaders);
	}
private:
	wstring Host;
	INTERNET_PORT Port;
	bool UseSSL;
	int ConnectionTimeout_ms;
	int IO_Timeout_ms;

	HINTERNET HostSession = nullptr;
	HINTERNET HostConnect = nullptr;

	void Connect()
	{
		if (HostConnect)
		{
			WinHttpCloseHandle(HostConnect);
			HostConnect = nullptr;
		}
		if (!HostSession)
		{
			HostSession = WinHttpOpen(L"HttpClient/1.0",
				WINHTTP_ACCESS_TYPE_NO_PROXY,
				WINHTTP_NO_PROXY_NAME,
				WINHTTP_NO_PROXY_BYPASS,
				0);
			if (!HostSession)
			{
				return;
			}

			DWORD MaxConnections = 16;
			WinHttpSetOption(HostSession, WINHTTP_OPTION_MAX_CONNS_PER_SERVER, &MaxConnections, sizeof(MaxConnections));

			WinHttpSetTimeouts(HostSession, ConnectionTimeout_ms, ConnectionTimeout_ms, IO_Timeout_ms, IO_Timeout_ms);

			DWORD Retries = 0;
			WinHttpSetOption(HostSession, WINHTTP_OPTION_CONNECT_RETRIES, &Retries, sizeof(Retries));

		}
		HostConnect = WinHttpConnect(HostSession, Host.c_str(), Port, 0);
	}



	HttpResult Request(const wchar_t* Method, const wstring& Path, const string* Body, const wstring& ExtraHeaders)
	{
		HttpResult Result;

		if (!IsConnected())
		{
			Connect();
			if (!IsConnected())
			{
				Result.Error = "Failed to connect (GetLastError=" + to_string(GetLastError()) + ")";
				return Result;
			}
		}

		DWORD Flags = UseSSL ? WINHTTP_FLAG_SECURE : 0;

		HINTERNET HostRequest = WinHttpOpenRequest(HostConnect, Method, Path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, Flags);

		if (!HostRequest)
		{
			Result.Error = "WinHttpOpenRequest failed (GetLastError=" + to_string(GetLastError()) + ")";
			Connect();
			return Result;
		}


		wstring Headers = L"Content-Type: application/json\r\n" + ExtraHeaders;

		auto T0 = chrono::steady_clock::now();

		const void* Payload = Body ? (const void*)Body->c_str() : WINHTTP_NO_REQUEST_DATA;
		const DWORD PayloadLength = Body ? (DWORD)Body->size() : 0;

		BOOL Sent = WinHttpSendRequest(HostRequest, Headers.c_str(), (DWORD)Headers.size(), (LPVOID)Payload, PayloadLength, PayloadLength, 0);

		if (!Sent)
		{
			const DWORD Err = GetLastError();

			Result.Timeout = (Err == ERROR_WINHTTP_TIMEOUT);
			Result.Error = "WinHttpSendRequest failed (GetLastError=" + to_string(Err) + ")";
			WinHttpCloseHandle(HostRequest);
			Connect();
			return Result;
		}


		BOOL RCVD = WinHttpReceiveResponse(HostRequest, nullptr);
		auto T1 = chrono::steady_clock::now();
		Result.Latency_ms = chrono::duration<double, milli>(T1 - T0).count();

		if (!RCVD)
		{
			DWORD Err = GetLastError();

			Result.Timeout = (Err == ERROR_WINHTTP_TIMEOUT);
			Result.Error = "WinHttpRecieveResponse failed (GetLastError=" + to_string(Err) + ")";
			WinHttpCloseHandle(HostRequest);
			Connect();
			return Result;
		}


		DWORD Status = 0;
		DWORD SZ = sizeof(DWORD);

		WinHttpQueryHeaders(HostRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &Status, &SZ, nullptr);

		Result.StatusCode = (int)Status;


		char Buffer[8192];
		DWORD Read = 0;
		string ResponseBody;
		DWORD Avail = 0;

		do
		{
			if (!WinHttpQueryDataAvailable(HostRequest, &Avail))
				break;

			if (Avail == 0)
				break;

			vector<char> Buffer(Avail);
			DWORD Read = 0;
			if (!WinHttpReadData(HostRequest, Buffer.data(), Avail, &Read))
				break;

			ResponseBody.append(Buffer.data(), Read);

		} while (Avail > 0);

		WinHttpCloseHandle(HostRequest);

		Result.Body = move(ResponseBody);
		Result.Success = (Status >= 200 && Status < 300);
		if (!Result.Success && Result.Error.empty())
		{
			Result.Error = "HTTP " + to_string(Status);
		}

		return Result;

	}

};