// Odoo Load Tester.cpp : This file contains the 'main' function. Program execution begins and ends there.
//
#include "json.h"
#include <fstream>
#include <iostream>
#include "token_bucket.h"
#include "http_client.h"


using json = nlohmann::json;
class LoadTester;

struct LoadTesterConfig
{
    double TargetRPS;
    double Duration;
    int MaxInFlight;
    int Threads;
    double RampUp;
    double Windows_S;
    float Burst_Capacity;
};

int main()
{
    std::wstring Host = L"scalableodooinstances.duckdns.org";
    INTERNET_PORT Port = 443;
    bool UseSSL = true;

    HttpClient Client(Host, Port, UseSSL);

    std::string db = "odooV19";
    std::string username = "admin";
    std::string password = "admin";

    json Payload = {
        {"jsonrpc", "2.0"},
        {"params", {
            {"db", db},
            {"login", username},
            {"password", password}
        }}
    };

    std::string Body = Payload.dump();

    auto Result = Client.Post(L"/web/session/authenticate", Body);

    std::cout << "Status: " << Result.StatusCode << "\n";
    std::cout << "Body: " << Result.Body << "\n";

    cout << "Lat: " << Result.Latency_ms << endl;
    if (!Result.Success) std::cout << "Error: " << Result.Error << "\n";
}


class LoadTester
{
public: 
    LoadTester(LoadTesterConfig LoadTesterConfig, void* RequestPool) :
        LoadTesterConfig(LoadTesterConfig), RequestPool(RequestPool) {
    };


    void Run()
    {

    }

private:
    LoadTesterConfig LoadTesterConfig;
    void* RequestPool;

    void Worker() {

    }
};