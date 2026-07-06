#pragma once
#include <string>
#include "json.h"
#include <functional>

using namespace std;
using json = nlohmann::json;

struct RequestEntry
{
	string Name;
	double Weight;
	function<HttpResult(HttpClient&)> Fn;
};

vector<RequestEntry>  AvailableRequests(string Db, int uid, string Password, wstring Host) 
{
	vector<RequestEntry> Entries;
	std::wstring wDb(Db.begin(), Db.end());
	const wstring ExtraHeaders = L"X-Odoo-Database:" + wDb + L"\r\n";
	Entries.push_back(RequestEntry{
	"read_res_partner",
	3.0, // weight - fires 3x as often as "authenticate"
	[Db, uid, Password, Host, ExtraHeaders](HttpClient& Client) -> HttpResult
	{
		json Payload = {
			{"jsonrpc", "2.0"},
			{"method", "call"},
			{"params", {
				{"service","object"},
				{"method", "execute_kw"},
				{"args", json::array({
				Db,
				uid,
				Password,
			"res.partner",                                               // 4. Odoo Model
			"search_read",                                               // 5. Odoo Method
			json::array({ json::array(), json::array({"id", "name"}) }), // 6. Positional args (Domain, Fields)
			{ {"limit", 10} }                                            // 7. Keyword args (Kwargs)
			})}
			}}
		};

		auto Result = Client.Post(L"/jsonrpc", Payload.dump(), ExtraHeaders);
		return Result;
	}
	});

	//Entries.push_back(RequestEntry{
	//"read_res_partner",
	//1.0, // weight - fires 3x as often as "authenticate"
	//[Db, uid, Password, Host, ExtraHeaders](HttpClient& Client) -> HttpResult
	//{
	//	json Payload = {
	//		{"jsonrpc", "2.0"},
	//		{"method", "call"},
	//		{"params", {
	//			{"service","object"},
	//			{"method", "execute_kw"},
	//			{"args", json::array({
	//			Db,
	//			uid,
	//			Password,
	//		"res.partner",                                               // 4. Odoo Model
	//		"search_read",                                               // 5. Odoo Method

	//		json::array({
	//			json::array({ json::array({"name", "ilike", "77"}) }), // Wrapped in an extra layer for the Domain
	//			json::array({"id", "name"})                            // Fields array
	//		}),
	//		{  }                                           // 7. Keyword args (Kwargs)
	//		})}
	//		}}
	//	};
		//auto Result = Client.Post(L"/jsonrpc", Payload.dump(), ExtraHeaders);
	//	return Result;
	//}
	//});

	return Entries;
}

