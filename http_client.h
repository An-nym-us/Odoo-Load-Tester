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
	};



private:
	wstring Host;
	INTERNET_PORT Port;
	bool UseSSL;
	int ConnectionTimeout_ms;
	int IO_Timeout_ms;
};