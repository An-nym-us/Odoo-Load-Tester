#pragma once
// ═════════════════════════════════════════════════════════════════════════
//  AvailableRequests() — full port of the v2.3 ALL_SCENARIOS table into the
//  new RequestEntry { Name, Weight, Fn(HttpClient&) } format.
//
//  Every scenario from the old scenario table is represented here as one
//  RequestEntry. Multi-step scenarios (create -> confirm -> validate, etc.)
//  are implemented as multiple sequential Client.Post/Get calls inside a
//  single lambda, returning the HttpResult of the final call — matching how
//  the old create_then_act()/create_then_act2() compound helpers worked,
//  just flattened into one function instead of a Session-threaded chain.
//
//  Weights are carried over unchanged from the old table so relative
//  scenario frequency is preserved.
// ═════════════════════════════════════════════════════════════════════════
#include <string>
#include <vector>
#include <functional>
#include "json.h"
#include "requests_helpers.h"

using json = nlohmann::json;
using std::string;
using std::wstring;
using std::vector;
using std::function;

struct RequestEntry {
    string Name;
    double Weight;
    function<HttpResult(HttpClient&)> Fn;
};

// ─────────────────────────────────────────────────────────────────────────
// NOTE ON HttpResult USAGE BELOW
// This file assumes:
//   HttpResult Client.Post(wstring path, string body, wstring extraHeaders);
//   HttpResult Client.Get (wstring path, wstring extraHeaders);
//   HttpResult has: bool Success; string Body; size_t BytesTransferred;
// If your HttpClient/HttpResult shapes differ, adjust DoPost/DoGet only —
// every scenario below is written against those two wrapper calls, not
// against HttpClient directly, to keep the blast radius small if that
// assumption is wrong.
// ─────────────────────────────────────────────────────────────────────────

vector<RequestEntry> AvailableRequests(string Db, int uid, string Password, wstring Host,
    SeedConfig Cfg = SeedConfig{}) {

    vector<RequestEntry> Entries;

    std::wstring wDb(Db.begin(), Db.end());
    const wstring ExtraHeaders = L"X-Odoo-Database:" + wDb + L"\r\n";

    // Local wrappers so scenario bodies read like the old do_post/do_get calls.
    auto DoPost = [ExtraHeaders](HttpClient& Client, const json& payload) -> HttpResult {
        return Client.Post(L"/jsonrpc", payload.dump(), ExtraHeaders);
        };
    auto DoGet = [ExtraHeaders](HttpClient& Client, const wstring& path) -> HttpResult {
        return Client.Get(path, ExtraHeaders);
        };

    // ═══════════════════════════════════════════════════════════════════
    // BASE / PARTNER
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "res.partner", 15.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "res.partner",
                "name,email,phone,customer_rank", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "res.partner.supplier", 4.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "res.partner",
                "name,email,phone", 10,
                json::array({ json::array({"supplier_rank", ">", 0}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "res.users", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "res.users",
                "name,login,active", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "res.currency", 2.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "res.currency",
                "name,symbol,rate", 20,
                json::array({ json::array({"active", "=", true}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "ir.model", 2.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "ir.model",
                "name,model,state", 20);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "res.partner/create", 5.0,
        [=](HttpClient& Client) -> HttpResult {
            string nm = RndStr("LT_Partner");
            json vals = { {"name", nm}, {"email", nm + "@lt.local"}, {"customer_rank", 1} };
            auto payload = CallKw(Db, uid, Password, "res.partner", "create",
                json::array({ json::array({vals}) }));
            return DoPost(Client, payload);
        } });

    // ═══════════════════════════════════════════════════════════════════
    // PRODUCT
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "product.product", 12.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "product.product",
                "name,list_price,qty_available,default_code", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "product.template", 8.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "product.template",
                "name,list_price,categ_id,type,sale_ok", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "product.category", 5.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "product.category",
                "name,complete_name,parent_id", 20);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "product.pricelist", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "product.pricelist",
                "name,currency_id", 10,
                json::array({ json::array({"active", "=", true}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "product.template/create", 5.0,
        [=](HttpClient& Client) -> HttpResult {
            string nm = RndStr("LT_Prod");
            string ref = "LT-" + std::to_string(Rnd(10000, 99999));
            json vals = {
                {"name", nm},
                {"type", "consu"},
                {"default_code", ref},
                {"list_price", Rnd(100, 9999) * 0.01 * 100},
                {"standard_price", Rnd(50, 5000) * 0.01 * 100},
                {"categ_id", 1},
                {"sale_ok", true},
                {"purchase_ok", true}
            };
            auto payload = CallKw(Db, uid, Password, "product.template", "create",
                json::array({ json::array({vals}) }));
            return DoPost(Client, payload);
        } });
    // ═══════════════════════════════════════════════════════════════════
    // SALES
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "sale.order", 12.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "sale.order",
                "name,partner_id,amount_total,state,date_order", 10,
                json::array({ json::array({"state", "=", "sale"}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "sale.order.line", 5.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "sale.order.line",
                "order_id,product_id,product_uom_qty,price_unit", 15);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "sale.order/create", 4.0,
        [=](HttpClient& Client) -> HttpResult {
            json vals = { {"partner_id", 1}, {"state", "draft"},
                          {"note", "LT_" + std::to_string(Rnd(100000, 999999))} };
            auto payload = CallKw(Db, uid, Password, "sale.order", "create",
                json::array({ json::array({vals}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "sale.order/confirm", 4.0,
        [=](HttpClient& Client) -> HttpResult {
            json line = {
                {"product_id", Cfg.seed_product_id},
                {"product_uom_qty", Rnd(1, 10)},
                {"price_unit", Rnd(10, 1000)}
            };
            json vals = {
                {"partner_id", 1},
                {"note", "LT_SO_" + std::to_string(Rnd(100000, 999999))},
                {"order_line", json::array({ json::array({0, 0, line}) })}
            };
            auto createPayload = CallKw(Db, uid, Password, "sale.order", "create",
                json::array({ json::array({vals}) }));
            HttpResult cr = DoPost(Client, createPayload);
            if (!cr.Success || !RpcOk(cr.Body)) return cr;

            int newId = ParseCreatedId(cr.Body);
            if (newId <= 0) return cr;

            auto confirmPayload = CallKw(Db, uid, Password, "sale.order", "action_confirm",
                json::array({ json::array({newId}) }));
            return DoPost(Client, confirmPayload);
        } });

    // ═══════════════════════════════════════════════════════════════════
    // PURCHASE
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "purchase.order", 8.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "purchase.order",
                "name,partner_id,amount_total,state,date_order", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "purchase.order/create", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            json vals = { {"partner_id", 1}, {"state", "draft"} };
            auto payload = CallKw(Db, uid, Password, "purchase.order", "create",
                json::array({ json::array({vals}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "purchase.order/confirm", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            json line = {
                {"product_id", Cfg.seed_product_id},
                {"product_qty", Rnd(1, 20)},
                {"price_unit", Rnd(5, 500)},
                {"date_planned", "2025-12-31 00:00:00"}
            };
            json vals = {
                {"partner_id", 1},
                {"order_line", json::array({ json::array({0, 0, line}) })}
            };
            auto createPayload = CallKw(Db, uid, Password, "purchase.order", "create",
                json::array({ json::array({vals}) }));
            HttpResult cr = DoPost(Client, createPayload);
            if (!cr.Success || !RpcOk(cr.Body)) return cr;

            int newId = ParseCreatedId(cr.Body);
            if (newId <= 0) return cr;

            auto confirmPayload = CallKw(Db, uid, Password, "purchase.order", "button_confirm",
                json::array({ json::array({newId}) }));
            return DoPost(Client, confirmPayload);
        } });

    // ═══════════════════════════════════════════════════════════════════
    // ACCOUNTING
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "account.move.invoice", 10.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "account.move",
                "name,partner_id,amount_total,state,invoice_date", 10,
                json::array({ json::array({"move_type", "=", "out_invoice"}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "account.move.bill", 5.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "account.move",
                "name,partner_id,amount_total,state", 10,
                json::array({ json::array({"move_type", "=", "in_invoice"}) }));
            return DoPost(Client, payload);
        } });

    //Entries.push_back(RequestEntry{ "account.move/create", 3.0,
    //    [=](HttpClient& Client) -> HttpResult {
    //        json vals = { {"move_type"}, {"partner_id", 1},
    //                      {"ref", "LT_" + std::to_string(Rnd(100000, 999999))} };
    //        auto payload = CallKw(Db, uid, Password, "account.move", "create",
    //            json::array({ json::array({vals}) }));
    //        return DoPost(Client, payload);
    //    } });

    //Entries.push_back(RequestEntry{ "account.move/post", 3.0,
    //    [=](HttpClient& Client) -> HttpResult {
    //        json line = {
    //            {"name", "LT Service"},
    //            {"quantity", Rnd(1, 5)},
    //            {"price_unit", Rnd(50, 500)}
    //        };
    //        json vals = {
    //            {"move_type"},
    //            {"partner_id", 1},
    //            {"ref", "LT_INV_" + std::to_string(Rnd(100000, 999999))},
    //            {"invoice_line_ids", json::array({ json::array({0, 0, line}) })}
    //        };
    //        auto createPayload = CallKw(Db, uid, Password, "account.move", "create",
    //            json::array({ json::array({vals}) }));
    //        HttpResult cr = DoPost(Client, createPayload);
    //        if (!cr.Success || !RpcOk(cr.Body)) return cr;

    //        int newId = ParseCreatedId(cr.Body);
    //        if (newId <= 0) return cr;

    //        auto postPayload = CallKw(Db, uid, Password, "account.move", "action_post",
    //            json::array({ json::array({newId}) }));
    //        return DoPost(Client, postPayload);
    //    } });

    Entries.push_back(RequestEntry{ "account.account", 5.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "account.account",
                "code,name,account_type", 20);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "account.journal", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "account.journal",
                "name,type,currency_id", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "account.payment", 4.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "account.payment",
                "name,partner_id,amount,state,payment_type,date", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "account.tax", 2.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "account.tax",
                "name,amount,type_tax_use,active", 20);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "account.move.line", 4.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "account.move.line",
                "move_id,account_id,debit,credit,partner_id", 15,
                json::array({ json::array({"display_type", "not in",
                    json::array({"line_section", "line_note"})}) }));
            return DoPost(Client, payload);
        } });

    // ═══════════════════════════════════════════════════════════════════
    // INVENTORY
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "stock.picking.in", 8.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "stock.picking",
                "name,state,partner_id,scheduled_date", 10,
                json::array({ json::array({"picking_type_code", "=", "incoming"}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "stock.picking.out", 6.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "stock.picking",
                "name,state,partner_id,date_done", 10,
                json::array({ json::array({"picking_type_code", "=", "outgoing"}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "stock.quant", 6.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "stock.quant",
                "product_id,location_id,quantity,reserved_quantity", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "stock.location", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "stock.location",
                "name,complete_name", 15,
                json::array({ json::array({"usage", "=", "internal"}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "stock.warehouse", 2.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "stock.warehouse",
                "name,code,lot_stock_id", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "stock.lot", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "stock.lot",
                "name,product_id,ref,expiration_date", 10);
            return DoPost(Client, payload);
        } });

    // stock.picking/transfer — create an internal transfer with 3 move
    // lines, then action_confirm it.
    //Entries.push_back(RequestEntry{ "stock.picking/transfer", 10.0,
    //    [=](HttpClient& Client) -> HttpResult {
    //        int pid = Cfg.seed_product_id;
    //        int lsrc = Cfg.seed_location_src;
    //        int ldst = Cfg.seed_location_dst;
    //        int ptype = Cfg.seed_picking_type_int;

    //        auto mkMove = [&](const string& name, int qty) {
    //            return json::array({0, 0, json{
    //                {"name", name}, {"product_id", pid},
    //                {"product_uom_qty", qty}, {"product_uom", 1},
    //                {"location_id", lsrc}, {"location_dest_id", ldst}
    //            }});
    //            };

    //        json vals = {
    //            {"name", "LT/INT/" + std::to_string(Rnd(100000, 999999))},
    //            {"picking_type_id", ptype},
    //            {"location_id", lsrc},
    //            {"location_dest_id", ldst},
    //            {"move_ids", json::array({
    //                mkMove("LT move 1", Rnd(1, 10)),
    //                mkMove("LT move 2", Rnd(1, 5)),
    //                mkMove("LT move 3", Rnd(1, 3))
    //            })}
    //        };

    //        auto createPayload = CallKw(Db, uid, Password, "stock.picking", "create",
    //            json::array({ json::array({vals}) }));
    //        HttpResult cr = DoPost(Client, createPayload);
    //        if (!cr.Success || !RpcOk(cr.Body)) return cr;

    //        int newId = ParseCreatedId(cr.Body);
    //        if (newId <= 0) return cr;

    //        auto confirmPayload = CallKw(Db, uid, Password, "stock.picking", "action_confirm",
    //            json::array({ json::array({newId}) }));
    //        return DoPost(Client, confirmPayload);
    //    } });

    // stock.picking/validate — full create -> confirm -> set qty -> validate chain.
    //Entries.push_back(RequestEntry{ "stock.picking/validate", 7.0,
    //    [=](HttpClient& Client) -> HttpResult {
    //        int pid = Cfg.seed_product_id;
    //        int lsrc = Cfg.seed_location_src;
    //        int ldst = Cfg.seed_location_dst;
    //        int ptype = Cfg.seed_picking_type_int;

    //        json moveLine = {
    //            {"name", "LT val move 1"}, {"product_id", pid},
    //            {"product_uom_qty", 1}, {"product_uom", 1}, {"quantity", 1},
    //            {"location_id", lsrc}, {"location_dest_id", ldst}
    //        };
    //        json vals = {
    //            {"name", "LT/VAL/" + std::to_string(Rnd(100000, 999999))},
    //            {"picking_type_id", ptype},
    //            {"location_id", lsrc},
    //            {"location_dest_id", ldst},
    //            {"immediate_transfer", true},
    //            {"move_ids", json::array({ json::array({0, 0, moveLine}) })}
    //        };

    //        auto createPayload = CallKw(Db, uid, Password, "stock.picking", "create",
    //            json::array({ json::array({vals}) }));
    //        HttpResult cr = DoPost(Client, createPayload);
    //        if (!cr.Success || !RpcOk(cr.Body)) return cr;

    //        int newId = ParseCreatedId(cr.Body);
    //        if (newId <= 0) return cr;

    //        HttpResult conf = DoPost(Client, CallKw(Db, uid, Password, "stock.picking",
    //            "action_confirm", json::array({ json::array({newId}) })));
    //        if (!conf.Success || !RpcOk(conf.Body)) return conf;

    //        // best-effort, same as old code (ignored return in old scenario)
    //        DoPost(Client, CallKw(Db, uid, Password, "stock.picking",
    //            "action_set_quantities_to_demand", json::array({ json::array({newId}) })));

    //        return DoPost(Client, CallKw(Db, uid, Password, "stock.picking",
    //            "button_validate", json::array({ json::array({newId}) })));
    //    } });

    // stock.picking/receipt — incoming picking with 2 move lines, then confirm.
    //Entries.push_back(RequestEntry{ "stock.picking/receipt", 7.0,
    //    [=](HttpClient& Client) -> HttpResult {
    //        int pid = Cfg.seed_product_id;
    //        int ptype = Cfg.seed_picking_type_in;
    //        int ldst = Cfg.seed_location_src;
    //        int lsrc = 8; // matches old hardcoded supplier-ish source location

    //        auto mkMove = [&](const string& name, int qty) {
    //            return json::array({0, 0, json{
    //                {"name", name}, {"product_id", pid},
    //                {"product_uom_qty", qty}, {"product_uom", 1},
    //                {"location_id", lsrc}, {"location_dest_id", ldst}
    //            }});
    //            };

    //        json vals = {
    //            {"name", "LT/REC/" + std::to_string(Rnd(100000, 999999))},
    //            {"picking_type_id", ptype},
    //            {"location_id", lsrc},
    //            {"location_dest_id", ldst},
    //            {"move_ids", json::array({
    //                mkMove("LT receipt line 1", Rnd(1, 50)),
    //                mkMove("LT receipt line 2", Rnd(1, 20))
    //            })}
    //        };

    //        auto createPayload = CallKw(Db, uid, Password, "stock.picking", "create",
    //            json::array({ json::array({vals}) }));
    //        HttpResult cr = DoPost(Client, createPayload);
    //        if (!cr.Success || !RpcOk(cr.Body)) return cr;

    //        int newId = ParseCreatedId(cr.Body);
    //        if (newId <= 0) return cr;

    //        auto confirmPayload = CallKw(Db, uid, Password, "stock.picking", "action_confirm",
    //            json::array({ json::array({newId}) }));
    //        return DoPost(Client, confirmPayload);
    //    } });

    // ═══════════════════════════════════════════════════════════════════
    // HR
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "hr.employee", 5.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "hr.employee",
                "name,department_id,job_title,work_email,active", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "hr.department", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "hr.department",
                "name,parent_id,manager_id", 15);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "hr.job", 2.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "hr.job",
                "name,department_id,no_of_employee", 15);
            return DoPost(Client, payload);
        } });


    Entries.push_back(RequestEntry{ "hr.attendance", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "hr.attendance",
                "employee_id,check_in,check_out,worked_hours", 10);
            return DoPost(Client, payload);
        } });

    // ═══════════════════════════════════════════════════════════════════
    // PROJECT
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "project.task", 8.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "project.task",
                "name,project_id,user_ids,stage_id,priority,date_deadline", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "project.task/create", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            string nm = RndStr("LT_Task");
            json vals = { {"name", nm}, {"description", "Load test task"} };
            auto payload = CallKw(Db, uid, Password, "project.task", "create",
                json::array({ json::array({vals}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "project.project", 5.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "project.project",
                "name,user_id,partner_id,stage_id,task_count", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "account.analytic.line", 4.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "account.analytic.line",
                "name,employee_id,unit_amount,date", 10,
                json::array({ json::array({"employee_id", "!=", false}) }));
            return DoPost(Client, payload);
        } });

    // ═══════════════════════════════════════════════════════════════════
    // CRM
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "crm.lead.opp", 7.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "crm.lead",
                "name,partner_id,expected_revenue,stage_id,user_id,probability", 10,
                json::array({ json::array({"type", "=", "opportunity"}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "crm.lead", 4.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "crm.lead",
                "name,partner_name,email_from,user_id,stage_id", 10,
                json::array({ json::array({"type", "=", "lead"}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "crm.lead/create", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            string nm = RndStr("LT_Opp");
            json vals = {
                {"name", nm}, {"type", "opportunity"},
                {"expected_revenue", Rnd(1000, 50000)}, {"partner_id", 1}
            };
            auto payload = CallKw(Db, uid, Password, "crm.lead", "create",
                json::array({ json::array({vals}) }));
            return DoPost(Client, payload);
        } });

    // ═══════════════════════════════════════════════════════════════════
    // MRP / MANUFACTURING
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "mrp.production", 4.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "mrp.production",
                "name,product_id,state,product_qty,date_start", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "mrp.bom", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "mrp.bom",
                "product_tmpl_id,type,product_qty,bom_line_ids", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "mrp.workcenter", 2.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "mrp.workcenter",
                "name,code,oee_target,time_efficiency", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "mrp.workorder", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "mrp.workorder",
                "name,production_id,workcenter_id,state,duration_expected", 10);
            return DoPost(Client, payload);
        } });

    // mrp.production/create+confirm — MO with 3 workorders, then confirm.
    Entries.push_back(RequestEntry{ "mrp.production/create+confirm", 0.5,
        [=](HttpClient& Client) -> HttpResult {
            int pid = Cfg.seed_product_id;
            int wc = Cfg.seed_wc_id;
            int bom = Cfg.seed_bom_id;

            auto mkWo = [&](const string& name, int duration) {
                return json::array({0, 0, json{
                    {"name", name}, {"workcenter_id", wc},
                    {"duration_expected", duration}, {"product_uom_id", 1}
                }});
                };

            json vals = {
                {"product_id", pid},
                {"product_qty", Rnd(1, 20)},
                {"bom_id", bom},
                {"workorder_ids", json::array({
                    mkWo("LT WO Setup", 30),
                    mkWo("LT WO Assembly", 60),
                    mkWo("LT WO QC", 15)
                })}
            };

            auto createPayload = CallKw(Db, uid, Password, "mrp.production", "create",
                json::array({ json::array({vals}) }));
            HttpResult cr = DoPost(Client, createPayload);
            if (!cr.Success || !RpcOk(cr.Body)) return cr;

            int moId = ParseCreatedId(cr.Body);
            if (moId <= 0) return cr;

            auto confirmPayload = CallKw(Db, uid, Password, "mrp.production", "action_confirm",
                json::array({ json::array({moId}) }));
            return DoPost(Client, confirmPayload);
        } });

    // mrp.production/start_wo — create -> confirm -> plan -> look up workorder -> start it.
    //Entries.push_back(RequestEntry{ "mrp.production/start_wo", 10.0,
    //    [=](HttpClient& Client) -> HttpResult {
    //        int pid = Cfg.seed_product_id;
    //        int wc = Cfg.seed_wc_id;
    //        int bom = Cfg.seed_bom_id;

    //        json wo = json::array({0, 0, json{
    //            {"name", "LT WO Start Test"}, {"workcenter_id", wc},
    //            {"duration_expected", 45}
    //        }});
    //        json vals = {
    //            {"product_id", pid}, {"product_qty", Rnd(1, 5)}, {"bom_id", bom},
    //            {"workorder_ids", json::array({ wo })}
    //        };

    //        HttpResult cr = DoPost(Client, CallKw(Db, uid, Password, "mrp.production",
    //            "create", json::array({ json::array({vals}) })));
    //        if (!cr.Success || !RpcOk(cr.Body)) return cr;
    //        int moId = ParseCreatedId(cr.Body);
    //        if (moId <= 0) return cr;

    //        HttpResult conf = DoPost(Client, CallKw(Db, uid, Password, "mrp.production",
    //            "action_confirm", json::array({ json::array({moId}) })));
    //        if (!conf.Success || !RpcOk(conf.Body)) return conf;

    //        // best-effort planning, ignored return in old scenario
    //        DoPost(Client, CallKw(Db, uid, Password, "mrp.production",
    //            "button_plan", json::array({ json::array({moId}) })));

    //        // find the workorder id for this MO
    //        auto woReadPayload = SearchReadPayload(Db, uid, Password, "mrp.workorder",
    //            "id,state", 1, json::array({ json::array({"production_id", "=", moId}) }));
    //        HttpResult woRead = DoPost(Client, woReadPayload);
    //        if (!woRead.Success || !RpcOk(woRead.Body)) return woRead;

    //        int woId = ParseFirstId(woRead.Body);
    //        if (woId <= 0) return woRead;

    //        return DoPost(Client, CallKw(Db, uid, Password, "mrp.workorder",
    //            "button_start", json::array({ json::array({woId}) })));
    //    } });

    // mrp.production/full_lifecycle — create -> confirm -> plan -> start -> finish -> write qty -> mark done.
    Entries.push_back(RequestEntry{ "mrp.production/full_lifecycle", 10.0,
        [=](HttpClient& Client) -> HttpResult {
            int pid = Cfg.seed_product_id;
            int wc = Cfg.seed_wc_id;
            int bom = Cfg.seed_bom_id;

            json wo = json::array({0, 0, json{
                {"name", "LT Full WO"}, {"workcenter_id", wc}, {"duration_expected", 10}
            }});
            json vals = {
                {"product_id", pid}, {"product_qty", 1}, {"bom_id", bom},
                {"workorder_ids", json::array({ wo })}
            };

            HttpResult cr = DoPost(Client, CallKw(Db, uid, Password, "mrp.production",
                "create", json::array({ json::array({vals}) })));
            if (!cr.Success || !RpcOk(cr.Body)) return cr;
            int moId = ParseCreatedId(cr.Body);
            if (moId <= 0) return cr;

            HttpResult conf = DoPost(Client, CallKw(Db, uid, Password, "mrp.production",
                "action_confirm", json::array({ json::array({moId}) })));
            if (!conf.Success || !RpcOk(conf.Body)) return conf;

            DoPost(Client, CallKw(Db, uid, Password, "mrp.production",
                "button_plan", json::array({ json::array({moId}) })));

            auto woReadPayload = SearchReadPayload(Db, uid, Password, "mrp.workorder",
                "id", 1, json::array({ json::array({"production_id", "=", moId}) }));
            HttpResult woRead = DoPost(Client, woReadPayload);

            int woId = -1;
            if (woRead.Success && RpcOk(woRead.Body)) woId = ParseFirstId(woRead.Body);

            if (woId > 0) {
                DoPost(Client, CallKw(Db, uid, Password, "mrp.workorder",
                    "button_start", json::array({ json::array({woId}) })));
                DoPost(Client, CallKw(Db, uid, Password, "mrp.workorder",
                    "button_finish", json::array({ json::array({woId}) })));
            }

            DoPost(Client, CallKw(Db, uid, Password, "mrp.production", "write",
                json::array({ json::array({moId}), json{ {"qty_producing", 1} } })));

            return DoPost(Client, CallKw(Db, uid, Password, "mrp.production",
                "button_mark_done", json::array({ json::array({moId}) })));
        } });

    // mrp.production/start_pause — create -> confirm -> plan -> start WO -> pause it.
    //Entries.push_back(RequestEntry{ "mrp.production/start_pause", 10.0,
    //    [=](HttpClient& Client) -> HttpResult {
    //        int pid = Cfg.seed_product_id;
    //        int wc = Cfg.seed_wc_id;
    //        int bom = Cfg.seed_bom_id;

    //        json wo = json::array({0, 0, json{
    //            {"name", "LT WO Pause Test"}, {"workcenter_id", wc}, {"duration_expected", 20}
    //        }});
    //        json vals = {
    //            {"product_id", pid}, {"product_qty", 2}, {"bom_id", bom},
    //            {"workorder_ids", json::array({ wo })}
    //        };

    //        HttpResult cr = DoPost(Client, CallKw(Db, uid, Password, "mrp.production",
    //            "create", json::array({ json::array({vals}) })));
    //        if (!cr.Success || !RpcOk(cr.Body)) return cr;
    //        int moId = ParseCreatedId(cr.Body);
    //        if (moId <= 0) return cr;

    //        HttpResult conf = DoPost(Client, CallKw(Db, uid, Password, "mrp.production",
    //            "action_confirm", json::array({ json::array({moId}) })));
    //        if (!conf.Success || !RpcOk(conf.Body)) return conf;

    //        DoPost(Client, CallKw(Db, uid, Password, "mrp.production",
    //            "button_plan", json::array({ json::array({moId}) })));

    //        auto woReadPayload = SearchReadPayload(Db, uid, Password, "mrp.workorder",
    //            "id", 1, json::array({ json::array({"production_id", "=", moId}) }));
    //        HttpResult woRead = DoPost(Client, woReadPayload);
    //        if (!woRead.Success || !RpcOk(woRead.Body)) return woRead;

    //        int woId = ParseFirstId(woRead.Body);
    //        if (woId <= 0) return woRead;

    //        DoPost(Client, CallKw(Db, uid, Password, "mrp.workorder",
    //            "button_start", json::array({ json::array({woId}) })));

    //        return DoPost(Client, CallKw(Db, uid, Password, "mrp.workorder",
    //            "button_pending", json::array({ json::array({woId}) })));
    //    } });

    // ═══════════════════════════════════════════════════════════════════
    // HELPDESK
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "helpdesk.ticket", 5.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "helpdesk.ticket",
                "name,partner_id,user_id,stage_id,priority,team_id", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "helpdesk.ticket/create", 2.0,
        [=](HttpClient& Client) -> HttpResult {
            string nm = RndStr("LT_Ticket");
            json vals = { {"name", nm}, {"description", "Load test ticket"} };
            auto payload = CallKw(Db, uid, Password, "helpdesk.ticket", "create",
                json::array({ json::array({vals}) }));
            return DoPost(Client, payload);
        } });

    // ═══════════════════════════════════════════════════════════════════
    // MAINTENANCE
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "maintenance.request", 4.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "maintenance.request",
                "name,equipment_id,stage_id,user_id,maintenance_type,priority", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "maintenance.equipment", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "maintenance.equipment",
                "name,category_id,technician_user_id", 10);
            return DoPost(Client, payload);
        } });

    // ═══════════════════════════════════════════════════════════════════
    // FLEET
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "fleet.vehicle", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "fleet.vehicle",
                "name,driver_id,model_id,state_id,license_plate", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "fleet.vehicle.model", 2.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "fleet.vehicle.model",
                "name,brand_id,vehicle_type", 15);
            return DoPost(Client, payload);
        } });

    // ═══════════════════════════════════════════════════════════════════
    // DISCUSS
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "mail.message", 2.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "mail.message",
                "body,author_id,date,model", 10,
                json::array({ json::array({"message_type", "in",
                    json::array({"email", "comment"})}) }));
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "mail.activity", 2.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "mail.activity",
                "summary,activity_type_id,user_id,date_deadline,res_model", 10);
            return DoPost(Client, payload);
        } });

    // ═══════════════════════════════════════════════════════════════════
    // QUALITY
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "quality.check", 2.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "quality.check",
                "name,product_id,lot_ids,quality_state,point_id", 10);
            return DoPost(Client, payload);
        } });

    Entries.push_back(RequestEntry{ "quality.alert", 2.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "quality.alert",
                "name,product_id,stage_id,team_id,priority", 10);
            return DoPost(Client, payload);
        } });

    // ═══════════════════════════════════════════════════════════════════
    // FILESTORE
    // Weight guide (unchanged from old table):
    //   list          — cheap: metadata only, no binary transfer.
    //   upload_small  — baseline write: ~10 KB.
    //   upload_medium — ~256 KB, stresses disk I/O + write buffer.
    //   upload_large  — ~1 MB, max write pressure; kept low weight.
    //   upload_pdf    — tiny real PDF; tests MIME sniffing + thumbnails.
    //   download      — raw binary serve; exercises read path + sendfile().
    //   download_image— image endpoint; may trigger resize on first hit.
    //   write_read    — full round-trip; highest compound latency, used sparingly.
    // ═══════════════════════════════════════════════════════════════════
    Entries.push_back(RequestEntry{ "filestore/list", 10.0,
        [=](HttpClient& Client) -> HttpResult {
            auto payload = SearchReadPayload(Db, uid, Password, "ir.attachment",
                "name,mimetype,file_size,res_model,res_id,store_fname", 20,
                json::array({ json::array({"type", "=", "binary"}) }));
            return DoPost(Client, payload);
        } });

    // Shared upload implementation used by small/medium/large variants.
    auto fsUpload = [=](HttpClient& Client, const string& b64Data,
        const string& label, const string& mimetype, const string& ext) -> HttpResult {
            string name = RndStr("LT_" + label) + "." + ext;
            size_t rawSize = Base64RawSize(b64Data);
            FsMetrics().bytes_uploaded.fetch_add(rawSize, std::memory_order_relaxed);

            auto payload = MakeAttachmentCreate(Db, uid, Password, name, mimetype, b64Data);
            HttpResult cr = DoPost(Client, payload);
            if (cr.Success && RpcOk(cr.Body)) {
                int newId = ParseCreatedId(cr.Body);
                if (newId > 0) DlPool().Push(newId);
            }
            return cr;
        };

    Entries.push_back(RequestEntry{ "filestore/upload_small", 20.0,
        [=](HttpClient& Client) -> HttpResult {
            return fsUpload(Client, FilestorePayloads::Get().small_b64,
                "upload_small", "application/octet-stream", "bin");
        } });

    Entries.push_back(RequestEntry{ "filestore/upload_medium", 8.0,
        [=](HttpClient& Client) -> HttpResult {
            return fsUpload(Client, FilestorePayloads::Get().medium_b64,
                "upload_medium", "application/octet-stream", "bin");
        } });

    Entries.push_back(RequestEntry{ "filestore/upload_large", 3.0,
        [=](HttpClient& Client) -> HttpResult {
            return fsUpload(Client, FilestorePayloads::Get().large_b64,
                "upload_large", "application/octet-stream", "bin");
        } });

    Entries.push_back(RequestEntry{ "filestore/upload_pdf", 10.0,
        [=](HttpClient& Client) -> HttpResult {
            return fsUpload(Client, FilestorePayloads::PDF_B64,
                "upload_pdf", "application/pdf", "pdf");
        } });

    // filestore/download — GET /web/content/<id>?download=true
    //Entries.push_back(RequestEntry{ "filestore/download", 25.0,
    //    [=](HttpClient& Client) -> HttpResult {
    //        int attId = DlPool().Pick();
    //        if (attId <= 0) {
    //            // No attachments uploaded yet in this run — return a
    //            // synthetic no-op result via a harmless read so the
    //            // scenario doesn't hard-fail the whole run at startup.
    //            return DoPost(Client, SearchReadPayload(Db, uid, Password,
    //                "ir.attachment", "id", 1));
    //        }
    //        wstring path = L"/web/content/" + std::to_wstring(attId) + L"?download=true";
    //        HttpResult r = DoGet(Client, path);
    //        if (r.Success)
    //            FsMetrics().bytes_downloaded.fetch_add(r.BytesTransferred, std::memory_order_relaxed);
    //        return r;
    //    } });

    //// filestore/download_image — GET /web/image/<id>
    //Entries.push_back(RequestEntry{ "filestore/download_image", 15.0,
    //    [=](HttpClient& Client) -> HttpResult {
    //        int attId = DlPool().Pick();
    //        if (attId <= 0) {
    //            return DoPost(Client, SearchReadPayload(Db, uid, Password,
    //                "ir.attachment", "id", 1));
    //        }
    //        wstring path = L"/web/image/" + std::to_wstring(attId);
    //        HttpResult r = DoGet(Client, path);
    //        if (r.Success)
    //            FsMetrics().bytes_downloaded.fetch_add(r.BytesTransferred, std::memory_order_relaxed);
    //        return r;
    //    } });

    //// filestore/write_read — upload a small file, then immediately GET it back.
    //Entries.push_back(RequestEntry{ "filestore/write_read", 9.0,
    //    [=](HttpClient& Client) -> HttpResult {
    //        string name = RndStr("LT_rtrip") + ".bin";
    //        const string& b64 = FilestorePayloads::Get().small_b64;
    //        size_t rawSize = Base64RawSize(b64);
    //        FsMetrics().bytes_uploaded.fetch_add(rawSize, std::memory_order_relaxed);

    //        auto createPayload = MakeAttachmentCreate(Db, uid, Password, name,
    //            "application/octet-stream", b64);
    //        HttpResult cr = DoPost(Client, createPayload);
    //        if (!cr.Success || !RpcOk(cr.Body)) return cr;

    //        int newId = ParseCreatedId(cr.Body);
    //        if (newId <= 0) return cr;
    //        DlPool().Push(newId);

    //        wstring path = L"/web/content/" + std::to_wstring(newId) + L"?download=true";
    //        HttpResult dr = DoGet(Client, path);
    //        if (dr.Success)
    //            FsMetrics().bytes_downloaded.fetch_add(dr.BytesTransferred, std::memory_order_relaxed);
    //        return dr;
    //    } });

    return Entries;
}