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
		Rate(Rate), Capacity(Capacity), Tokens(Capacity)
	{
		LastRefill = chrono::steady_clock::now();
	};

	// Instantly changes the rate/capacity (no ramping). Cancels any in-progress ramp.
	void SetRate(double NewRate, double NewCapacity = -1.0)
	{
		lock_guard<mutex> Lock(Mutex);
		Refill();
		Rate = max(NewRate, 0.0001);
		if (NewCapacity >= 0.0)
		{
			Capacity = NewCapacity;
			Tokens = min(Tokens, Capacity);
		}
		Ramping = false;
	}

	double CurrentRate()
	{
		lock_guard<mutex> Lock(Mutex);
		UpdateRampRate();
		return Rate;
	}
	// Begins a linear ramp of Rate from its current value up to TargetRate,
	// over RampSeconds. Call once at the start of a run. If RampSeconds <= 0,
	// jumps straight to TargetRate.
	void StartRampUp(double TargetRate, double RampSeconds)
	{
		lock_guard<mutex> Lock(Mutex);
		Refill();

		RampStartRate = Rate;
		RampTargetRate = max(TargetRate, 0.0001);
		RampDuractionSeconds = RampSeconds;
		RampStartTime = chrono::steady_clock::now();

		if (RampSeconds <= 0.0)
		{
			Rate = RampTargetRate;
			Ramping = false;
		}
		else
		{
			Ramping = true;
		}
	}

	// Blocks the calling thread until a single token is available.
	void Acquire()
	{
		while (true)
		{
			double Wait = 0.0;
			{
				lock_guard<mutex> Lock(Mutex);
				UpdateRampRate();
				Refill();

				if (Tokens >= 1.0)
				{
					Tokens -= 1.0;
					return;
				}

				double Deficit = 1.0 - Tokens;
				Wait = (Rate > 0.0) ? (Deficit / Rate) : 0.05;
			}
			this_thread::sleep_for(chrono::duration<double>(min(Wait, 0.05)));
		}
	}

private:
	double Rate;
	double Capacity;
	double Tokens;
	chrono::steady_clock::time_point LastRefill;
	mutex Mutex;


	// RampUp

	bool Ramping = false;
	double RampStartRate = 0.0;
	double RampTargetRate = 0.0;
	double RampDuractionSeconds = 0.0;
	chrono::steady_clock::time_point RampStartTime;


	void UpdateRampRate()
	{
		if (!Ramping) return;

		const double ElaspedSeconds = chrono::duration<double>(chrono::steady_clock::now() - RampStartTime).count();

		if (ElaspedSeconds >= RampDuractionSeconds)
		{
			Rate = RampTargetRate;
			Ramping = false;
			return;
		}

		// Guaranteed safe: StartRampUp only sets Ramping=true when RampSeconds > 0,
		// and we already returned above if ElaspedSeconds >= RampDuractionSeconds.
		double T = ElaspedSeconds / RampDuractionSeconds;
		Rate = RampStartRate + (RampTargetRate - RampStartRate) * T;
	}



	void Refill()
	{
		auto now = chrono::steady_clock::now();
		double ElaspedSeconds = chrono::duration<double>(now - LastRefill).count();
		LastRefill = now;
		Tokens = min(Capacity, Tokens + ElaspedSeconds * Rate);
	}
};