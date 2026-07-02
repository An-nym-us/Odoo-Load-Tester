// Odoo Load Tester.cpp : This file contains the 'main' function. Program execution begins and ends there.
//
#include "json.h"
#include <fstream>s
#include <iostream>
using json = nlohmann::json;

int main()
{
    std::ifstream f("example.json");
    json data = json::parse(f);
    std::cout << "Hello World!\n";
    data.
}

