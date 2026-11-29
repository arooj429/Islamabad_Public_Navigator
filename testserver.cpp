#include "Navigator.h"
#include "httplib.h"
#include "json.hpp"

#include <iostream>
#include <string>
#include <cstdlib>
#include <random>
#include <unordered_map>
#include <mutex>
#include <fstream>
#include <ctime>
#include <algorithm>

using namespace std;
using json = nlohmann::json;

static unordered_map<string, time_t> adminSessions;
static mutex sessionsMutex;
static mutex feedbackMutex;
static mutex navigatorMutex;

static json loadFeedbackUnlocked() {
    ifstream in("feedback.json");
    if (!in) return json::array();
    try {
        json data;
        in >> data;
        return data.is_array() ? data : json::array();
    } catch (...) {
        return json::array();
    }
}

static json loadFeedback() {
    lock_guard<mutex> lock(feedbackMutex);
    return loadFeedbackUnlocked();
}

static bool appendFeedback(const json& item) {
    lock_guard<mutex> lock(feedbackMutex);
    json data = loadFeedbackUnlocked();
    data.push_back(item);
    ofstream out("feedback.json");
    if (!out) return false;
    out << data.dump(2);
    return out.good();
}

static string makeToken() {
    static const char chars[] =
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    random_device rd;
    mt19937 gen(rd());
    uniform_int_distribution<int> pick(0, static_cast<int>(sizeof(chars) - 2));
    string token;
    for (int i = 0; i < 48; ++i) token += chars[pick(gen)];
    return token;
}

static bool isAdmin(const httplib::Request& req) {
    if (!req.has_header("X-Admin-Token")) return false;
    const string token = req.get_header_value("X-Admin-Token");
    lock_guard<mutex> lock(sessionsMutex);
    auto it = adminSessions.find(token);
    if (it == adminSessions.end()) return false;
    if (time(nullptr) - it->second > 8 * 60 * 60) {
        adminSessions.erase(it);
        return false;
    }
    it->second = time(nullptr);
    return true;
}

static void jsonResponse(httplib::Response& res, const json& body, int status = 200) {
    res.status = status;
    res.set_content(body.dump(2), "application/json; charset=utf-8");
}

static bool readStop(const json& j, Stop& s) {
    try {
        s.id = j.at("id").get<int>();
        s.name = j.at("name").get<string>();
        s.area = j.value("area", string(""));
        s.latitude = j.value("latitude", 0.0);
        s.longitude = j.value("longitude", 0.0);
        return s.id > 0 && !s.name.empty() && s.name.size() <= 100 &&
            s.area.size() <= 100 && s.latitude >= -90 && s.latitude <= 90 &&
            s.longitude >= -180 && s.longitude <= 180;
    } catch (...) { return false; }
}

static bool readRoute(const json& j, Route& r) {
    try {
        r.id = j.at("id").get<int>();
        r.from = j.at("from").get<int>();
        r.to = j.at("to").get<int>();
        r.distance = j.at("distance").get<double>();
        r.fare = j.at("fare").get<double>();
        r.minutes = j.at("minutes").get<int>();
        return r.id > 0 && r.from != r.to && r.distance > 0 &&
            r.distance <= 1000 && r.fare >= 0 && r.fare <= 100000 &&
            r.minutes >= 0 && r.minutes <= 10000;
    } catch (...) { return false; }
}

int main() {
    Navigator navigator;
    httplib::Server server;

    if (!server.set_mount_point("/", "./frontend")) {
        cerr << "ERROR: frontend folder not found. Run from the project root.\n";
        return 1;
    }
    server.set_payload_max_length(1024 * 1024);

    server.Get("/api/test", [](const httplib::Request&, httplib::Response& res) {
        jsonResponse(res, {{"status","success"},
                           {"message","Islamabad Public Navigator connected"}});
    });

    server.Get("/api/stops", [&](const httplib::Request&, httplib::Response& res) {
        json out = json::array();
        {
            lock_guard<mutex> lock(navigatorMutex);
            for (const auto& s : navigator.getStops())
                out.push_back({{"id",s.id},{"name",s.name},{"area",s.area},
                               {"latitude",s.latitude},{"longitude",s.longitude}});
        }
        jsonResponse(res, out);
    });

    server.Get("/api/routes", [&](const httplib::Request&, httplib::Response& res) {
        json out = json::array();
        {
            lock_guard<mutex> lock(navigatorMutex);
            for (const auto& r : navigator.getRoutes())
                out.push_back({{"id",r.id},{"from",r.from},{"to",r.to},
                               {"distance",r.distance},{"fare",r.fare},{"minutes",r.minutes}});
        }
        jsonResponse(res, out);
    });

    server.Get("/api/journey", [&](const httplib::Request& req, httplib::Response& res) {
        if (!req.has_param("from") || !req.has_param("to")) {
            jsonResponse(res, {{"error","Provide from and to stop IDs"}}, 400); return;
        }
        try {
            int from = stoi(req.get_param_value("from"));
            int to = stoi(req.get_param_value("to"));
            string mode = req.has_param("mode") ? req.get_param_value("mode") : "distance";
            if (mode != "distance" && mode != "fare" && mode != "time") {
                jsonResponse(res, {{"error","Mode must be distance, fare or time"}}, 400); return;
            }
            Journey j;
            {
                lock_guard<mutex> lock(navigatorMutex);
                j = navigator.findRoute(from, to, mode);
            }
            jsonResponse(res, {{"found",j.found},{"distance",j.totalDistance},
                {"fare",j.totalFare},{"minutes",j.totalMinutes},{"stopIds",j.stopIds}});
        } catch (...) {
            jsonResponse(res, {{"error","Invalid request parameters"}}, 400);
        }
    });

    server.Get("/api/alternatives", [&](const httplib::Request& req, httplib::Response& res) {
        if (!req.has_param("from") || !req.has_param("to")) {
            jsonResponse(res, {{"error","Provide from and to stop IDs"}}, 400); return;
        }
        try {
            int from = stoi(req.get_param_value("from"));
            int to = stoi(req.get_param_value("to"));
            int limit = req.has_param("limit") ? stoi(req.get_param_value("limit")) : 5;
            string mode = req.has_param("mode") ? req.get_param_value("mode") : "distance";
            if (limit < 1 || limit > 25 ||
                (mode != "distance" && mode != "fare" && mode != "time")) {
                jsonResponse(res, {{"error","Invalid limit or journey mode"}}, 400); return;
            }
            vector<Journey> journeys;
            {
                lock_guard<mutex> lock(navigatorMutex);
                journeys = navigator.findAlternativeRoutes(from, to, limit, mode);
            }
            json out = json::array();
            for (const auto& j : journeys)
                out.push_back({{"found",j.found},{"distance",j.totalDistance},
                    {"fare",j.totalFare},{"minutes",j.totalMinutes},{"stopIds",j.stopIds}});
            jsonResponse(res, out);
        } catch (...) {
            jsonResponse(res, {{"error","Invalid request parameters"}}, 400);
        }
    });

    server.Post("/api/feedback", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json body = json::parse(req.body);
            string category = body.value("category", string("Overall"));
            string name = body.value("name", string("Passenger"));
            string message = body.value("message", string(""));
            int rating = body.value("rating", 0);
            const vector<string> allowed = {"Route Accuracy","Fare","Stops","Map","Overall"};
            if (find(allowed.begin(), allowed.end(), category) == allowed.end() ||
                rating < 1 || rating > 5 || message.empty() ||
                message.size() > 1000 || name.size() > 60) {
                jsonResponse(res, {{"error","Enter a valid category, 1-5 rating and message (max 1000 characters)."}}, 400);
                return;
            }
            if (!appendFeedback({{"category",category},
                {"name",name.empty() ? "Passenger" : name},
                {"rating",rating},{"message",message},{"timestamp",time(nullptr)}})) {
                jsonResponse(res, {{"error","Could not save feedback. Check folder permissions."}}, 500);
                return;
            }
            jsonResponse(res, {{"success",true},{"message","Thank you for your feedback!"}}, 201);
        } catch (...) {
            jsonResponse(res, {{"error","Invalid feedback data"}}, 400);
        }
    });

    server.Get("/api/admin/feedback", [](const httplib::Request& req, httplib::Response& res) {
        if (!isAdmin(req)) {
            jsonResponse(res, {{"error","Admin login required"}}, 401); return;
        }
        jsonResponse(res, loadFeedback());
    });

    server.Post("/api/admin/login", [](const httplib::Request& req, httplib::Response& res) {
        const char* configured = getenv("IPN_ADMIN_PASSWORD");
        const string expected = configured ? configured : "ChangeMe-Admin-2026";
        try {
            json body = json::parse(req.body);
            string password = body.value("password", string(""));
            if (password != expected) {
                jsonResponse(res, {{"error","Incorrect admin password"}}, 401); return;
            }
            string token = makeToken();
            {
                lock_guard<mutex> lock(sessionsMutex);
                adminSessions[token] = time(nullptr);
            }
            jsonResponse(res, {{"success",true},{"token",token}});
        } catch (...) {
            jsonResponse(res, {{"error","Invalid login request"}}, 400);
        }
    });

    server.Post("/api/admin/logout", [](const httplib::Request& req, httplib::Response& res) {
        if (req.has_header("X-Admin-Token")) {
            lock_guard<mutex> lock(sessionsMutex);
            adminSessions.erase(req.get_header_value("X-Admin-Token"));
        }
        jsonResponse(res, {{"success",true}});
    });

    server.Get("/api/admin/session", [](const httplib::Request& req, httplib::Response& res) {
        bool authenticated = isAdmin(req);
        jsonResponse(res, {{"authenticated",authenticated}}, authenticated ? 200 : 401);
    });

    server.Post("/api/admin/stops", [&](const httplib::Request& req, httplib::Response& res) {
        if (!isAdmin(req)) { jsonResponse(res,{{"error","Admin login required"}},401); return; }
        try {
            Stop s{};
            bool ok = readStop(json::parse(req.body), s);
            if (ok) { lock_guard<mutex> lock(navigatorMutex); ok = navigator.addStop(s); }
            if (!ok) { jsonResponse(res,{{"error","Could not add stop. Check ID and values."}},400); return; }
            jsonResponse(res,{{"success",true}});
        } catch (...) { jsonResponse(res,{{"error","Invalid stop data"}},400); }
    });

    server.Put(R"(/api/admin/stops/(\d+))", [&](const httplib::Request& req, httplib::Response& res) {
        if (!isAdmin(req)) { jsonResponse(res,{{"error","Admin login required"}},401); return; }
        try {
            Stop s{};
            json j = json::parse(req.body);
            j["id"] = stoi(req.matches[1]);
            bool ok = readStop(j,s);
            if (ok) { lock_guard<mutex> lock(navigatorMutex); ok = navigator.updateStop(s); }
            if (!ok) { jsonResponse(res,{{"error","Could not update stop"}},400); return; }
            jsonResponse(res,{{"success",true}});
        } catch (...) { jsonResponse(res,{{"error","Invalid stop data"}},400); }
    });

    server.Delete(R"(/api/admin/stops/(\d+))", [&](const httplib::Request& req, httplib::Response& res) {
        if (!isAdmin(req)) { jsonResponse(res,{{"error","Admin login required"}},401); return; }
        try {
            bool ok;
            { lock_guard<mutex> lock(navigatorMutex); ok = navigator.deleteStop(stoi(req.matches[1])); }
            if (!ok) { jsonResponse(res,{{"error","Stop not found"}},404); return; }
            jsonResponse(res,{{"success",true}});
        } catch (...) { jsonResponse(res,{{"error","Invalid stop ID"}},400); }
    });

    server.Post("/api/admin/routes", [&](const httplib::Request& req, httplib::Response& res) {
        if (!isAdmin(req)) { jsonResponse(res,{{"error","Admin login required"}},401); return; }
        try {
            Route r{};
            bool ok = readRoute(json::parse(req.body),r);
            if (ok) { lock_guard<mutex> lock(navigatorMutex); ok = navigator.addRoute(r); }
            if (!ok) { jsonResponse(res,{{"error","Could not add route. Check IDs and values."}},400); return; }
            jsonResponse(res,{{"success",true}});
        } catch (...) { jsonResponse(res,{{"error","Invalid route data"}},400); }
    });

    server.Put(R"(/api/admin/routes/(\d+))", [&](const httplib::Request& req, httplib::Response& res) {
        if (!isAdmin(req)) { jsonResponse(res,{{"error","Admin login required"}},401); return; }
        try {
            Route r{};
            json j = json::parse(req.body);
            j["id"] = stoi(req.matches[1]);
            bool ok = readRoute(j,r);
            if (ok) { lock_guard<mutex> lock(navigatorMutex); ok = navigator.updateRoute(r); }
            if (!ok) { jsonResponse(res,{{"error","Could not update route"}},400); return; }
            jsonResponse(res,{{"success",true}});
        } catch (...) { jsonResponse(res,{{"error","Invalid route data"}},400); }
    });

    server.Delete(R"(/api/admin/routes/(\d+))", [&](const httplib::Request& req, httplib::Response& res) {
        if (!isAdmin(req)) { jsonResponse(res,{{"error","Admin login required"}},401); return; }
        try {
            bool ok;
            { lock_guard<mutex> lock(navigatorMutex); ok = navigator.deleteRoute(stoi(req.matches[1])); }
            if (!ok) { jsonResponse(res,{{"error","Route not found"}},404); return; }
            jsonResponse(res,{{"success",true}});
        } catch (...) { jsonResponse(res,{{"error","Invalid route ID"}},400); }
    });

    cout << "\n============================================\n";
    cout << "  ISLAMABAD PUBLIC NAVIGATOR\n";
    cout << "  http://127.0.0.1:8080\n";
    cout << "  Press Ctrl+C to stop the server\n";
    cout << "  Demo admin password: ChangeMe-Admin-2026\n";
    cout << "  Set IPN_ADMIN_PASSWORD before public use\n";
    cout << "============================================\n\n";

    if (!server.listen("0.0.0.0", 8080)) {
        cerr << "Could not start server on port 8080. Is it already in use?\n";
        return 1;
    }
    return 0;
}
