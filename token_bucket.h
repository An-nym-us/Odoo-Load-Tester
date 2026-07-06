#pragma once
#include <algorithm>
#include <chrono>
#include <thread>
#include <mutex>


using namespace std;
class TokenBucket
{
public:
	TokenBucket(double Rate, double Capacity) :
		Rate(Rate), Capacity(Capacity) 
	{
		LastRefill = chrono::steady_clock::now();
	};

	void SetRate(double NewRate, double NewCapacity = 0)
	{
		Rate = max(NewRate, 0.0001);
		if (Capacity != 0 )
		{
			Capacity = NewCapacity;
		}
	}

	void Acquire()
	{
		while (true)
		{
			Mutex.lock();
			Refill();
			if (Tokens >= 1)
			{
				Tokens -= 1;
				return;
			}

			double Deficit = 1 - Tokens;
			double Wait = 0;
			if (Rate != 0)
			{
				Wait = Deficit / Rate;
			}
			else
			{
				Wait = 0;
			}
			Mutex.unlock();
			this_thread::sleep_for(chrono::duration<double>(min(Wait, 0.05)));
		}
	}

private:
	double Rate;
	double Capacity;
	double Tokens;
	chrono::steady_clock::time_point LastRefill;
	mutex Mutex;

	void Refill()
	{
		auto now = chrono::steady_clock::now();
		auto Elasped = now - LastRefill;
		LastRefill = now;
		Tokens = min(Capacity, Tokens + Elasped.count() * Rate);
	}
};