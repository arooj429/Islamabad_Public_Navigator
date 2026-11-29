#include "Navigator.h"

#include <fstream>
#include <sstream>
#include <queue>
#include <limits>
#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <unordered_set>

using namespace std;

namespace {
const double INF = numeric_limits<double>::infinity();

bool validMode(const string& mode) {
    return mode == "distance" || mode == "fare" || mode == "time";
}

double edgeCost(const Edge& e, const string& mode) {
    if (mode == "fare") return e.fare;
    if (mode == "time") return e.minutes;
    return e.distance;
}
}

Navigator::Navigator() {
    loadData();

    // Demo fallback is used only when stops.txt is missing or empty.
    if (stops.empty()) {
        stops = {
            {1,"Khanna Pul","Islamabad Expressway",33.6355,73.0860},
            {2,"Sohan","Sohan",33.6490,73.0790},
            {3,"Faizabad","Faizabad",33.6650,73.0750},
            {4,"Zero Point","G-7",33.6980,73.0650},
            {5,"PIMS Hospital","G-8",33.7100,73.0550},
            {6,"G-8 Markaz","G-8",33.6880,73.0500},
            {7,"G-9 Markaz","G-9",33.6900,73.0340},
            {8,"G-10 Markaz","G-10",33.6900,73.0130},
            {9,"F-10 Markaz","F-10",33.6960,72.9980},
            {10,"E-11 Markaz","E-11",33.7000,72.9780},
            {11,"F-8 Markaz","F-8",33.7100,73.0490},
            {12,"Saidpur Village","Saidpur",33.7370,73.0660},
            {13,"Bari Imam","Bari Imam",33.7400,73.0870},
            {14,"Quaid-e-Azam University","QAU",33.7470,73.1380},
            {15,"Golra Morh","Golra",33.6740,72.9580},
            {16,"NUST","H-12",33.6420,72.9900},
            {17,"I-9 Markaz","I-9",33.6600,73.0350},
            {18,"I-10 Markaz","I-10",33.6480,73.0290},
            {19,"I-11 Markaz","I-11",33.6670,72.9990},
            {20,"Nilore","Nilore",33.6500,73.3000},
            {21,"Bara Kahu","Bara Kahu",33.7380,73.1900},
            {22,"Capt. Naeem Tufail Shaheed Chowk","Park Road",33.6850,73.1300},
            {23,"Taramri","Taramri",33.6750,73.1450},
            {24,"Abpara Market","G-6",33.6844,73.0479},
            {25,"Pak Secretariat","Red Line corridor",33.7290,73.0890},
            {26,"Peshawar Mor","G-9",33.6820,73.0250},
            {27,"Islamabad International Airport","Airport",33.5490,72.8260},
            {28,"Gulberg","Gulberg",33.5700,73.1500},
            {29,"Rawat","Rawat",33.5000,73.1900},
            {30,"Mandi Morh","IJP Road",33.6600,73.0000}
        };
    }

    if (routes.empty()) {
        routes = {
            {101,1,2,3,50,8},{102,2,3,3,50,8},{103,3,4,5,50,12},
            {104,4,5,3,50,8},{105,5,6,2,50,6},{106,6,7,3,50,8},
            {107,7,8,3,50,8},{108,8,9,3,50,8},{109,9,10,4,50,10},
            {110,15,19,5,50,12},{111,19,18,3,50,8},{112,18,17,3,50,8},
            {113,17,16,4,50,10},{114,5,11,3,50,8},{115,11,12,4,50,10},
            {116,5,13,5,50,12},{117,13,14,5,50,12},{118,5,21,7,50,16},
            {119,21,22,8,50,18},{120,22,23,4,50,10},{121,23,20,12,50,25},
            {122,4,24,3,50,8},{123,26,7,3,50,8},{124,25,13,4,50,10},
            {125,28,3,10,50,22},{126,3,29,12,50,25},{127,26,15,8,50,18},
            {128,26,27,25,50,35},{129,1,23,10,50,20},{130,30,19,5,50,12},
            {131,6,24,1,30,4},{132,7,24,2.5,30,7},{133,8,26,2,30,6},
            {134,4,6,2,30,6},{135,4,11,2.5,30,7},{136,12,13,2,30,6},
            {137,16,30,3,30,8},{138,12,25,2.5,30,7},{139,6,11,2.5,30,7},
            {140,17,26,3.5,30,9}
        };
    }

    rebuildGraph();
    saveData();
}

void Navigator::loadData() {
    stops.clear();
    routes.clear();

    ifstream sf("stops.txt");
    string line;
    while (getline(sf, line)) {
        if (line.empty()) continue;
        stringstream ss(line);
        vector<string> fields;
        string part;
        while (getline(ss, part, '|')) fields.push_back(part);
        if (fields.size() < 3) continue;

        try {
            Stop s{};
            s.id = stoi(fields[0]);
            s.name = fields[1];
            s.area = fields[2];
            if (fields.size() > 3) s.latitude = stod(fields[3]);
            if (fields.size() > 4) s.longitude = stod(fields[4]);

            if (s.id > 0 && !s.name.empty() &&
                s.latitude >= -90 && s.latitude <= 90 &&
                s.longitude >= -180 && s.longitude <= 180) {
                stops.push_back(s);
            }
        } catch (...) {}
    }

    // Ignore duplicate stop IDs so map indexing remains deterministic.
    sort(stops.begin(), stops.end(), [](const Stop& a, const Stop& b) {
        return a.id < b.id;
    });
    stops.erase(unique(stops.begin(), stops.end(),
        [](const Stop& a, const Stop& b) { return a.id == b.id; }), stops.end());

    ifstream rf("routes.txt");
    while (getline(rf, line)) {
        if (line.empty()) continue;
        stringstream ss(line);
        Route r{};
        if (!(ss >> r.id >> r.from >> r.to >> r.distance)) continue;
        if (!(ss >> r.fare)) r.fare = 50.0;
        if (!(ss >> r.minutes)) r.minutes = static_cast<int>(ceil(r.distance * 3.0));

        if (r.id > 0 && r.from != r.to && r.distance > 0 &&
            r.fare >= 0 && r.minutes >= 0) {
            routes.push_back(r);
        }
    }

    sort(routes.begin(), routes.end(), [](const Route& a, const Route& b) {
        return a.id < b.id;
    });
    routes.erase(unique(routes.begin(), routes.end(),
        [](const Route& a, const Route& b) { return a.id == b.id; }), routes.end());

    rebuildGraph();
}

bool Navigator::saveData() const {
    ofstream sf("stops.txt");
    if (!sf) return false;
    sf.precision(10);
    for (const auto& s : stops)
        sf << s.id << '|' << s.name << '|' << s.area << '|'
           << s.latitude << '|' << s.longitude << '\n';
    sf.close();
    if (!sf.good()) return false;

    ofstream rf("routes.txt");
    if (!rf) return false;
    rf.precision(10);
    for (const auto& r : routes)
        rf << r.id << ' ' << r.from << ' ' << r.to << ' '
           << r.distance << ' ' << r.fare << ' ' << r.minutes << '\n';
    rf.close();
    return rf.good();
}

void Navigator::rebuildGraph() {
    graph.assign(stops.size(), {});
    indexById.clear();

    for (int i = 0; i < static_cast<int>(stops.size()); ++i)
        indexById[stops[i].id] = i;

    for (const auto& r : routes) {
        auto a = indexById.find(r.from);
        auto b = indexById.find(r.to);
        if (a == indexById.end() || b == indexById.end()) continue;
        if (r.from == r.to || r.distance <= 0 || r.fare < 0 || r.minutes < 0) continue;

        graph[a->second].push_back({b->second, r.distance, r.fare, r.minutes});
        graph[b->second].push_back({a->second, r.distance, r.fare, r.minutes});
    }
}

vector<Stop> Navigator::getStops() const { return stops; }
vector<Route> Navigator::getRoutes() const { return routes; }

Journey Navigator::findRoute(int fromStopId, int toStopId, const string& mode) const {
    Journey result;
    if (!validMode(mode) || !indexById.count(fromStopId) ||
        !indexById.count(toStopId) || fromStopId == toStopId) return result;

    const int start = indexById.at(fromStopId);
    const int goal = indexById.at(toStopId);
    vector<double> best(stops.size(), INF), fares(stops.size(), 0), distances(stops.size(), 0);
    vector<int> times(stops.size(), 0), parent(stops.size(), -1);

    using Item = pair<double, int>;
    priority_queue<Item, vector<Item>, greater<Item>> pq;
    best[start] = 0;
    pq.push({0, start});

    while (!pq.empty()) {
        auto [cost, u] = pq.top();
        pq.pop();
        if (cost > best[u]) continue;
        if (u == goal) break;

        for (const auto& e : graph[u]) {
            const double nextCost = cost + edgeCost(e, mode);
            if (nextCost < best[e.to]) {
                best[e.to] = nextCost;
                fares[e.to] = fares[u] + e.fare;
                distances[e.to] = distances[u] + e.distance;
                times[e.to] = times[u] + e.minutes;
                parent[e.to] = u;
                pq.push({nextCost, e.to});
            }
        }
    }

    if (!isfinite(best[goal])) return result;

    result.found = true;
    result.totalDistance = distances[goal];
    result.totalFare = fares[goal];
    result.totalMinutes = times[goal];

    for (int v = goal; v != -1; v = parent[v])
        result.stopIds.push_back(stops[v].id);
    reverse(result.stopIds.begin(), result.stopIds.end());
    return result;
}

vector<Journey> Navigator::findAlternativeRoutes(
    int fromStopId, int toStopId, int maxRoutes, const string& mode) const {

    vector<Journey> results;
    if (!validMode(mode) || maxRoutes < 1 || maxRoutes > 25 ||
        fromStopId == toStopId || !indexById.count(fromStopId) ||
        !indexById.count(toStopId)) return results;

    struct State { Journey journey; int node; double cost; };
    struct Compare {
        bool operator()(const State& a, const State& b) const {
            return a.cost > b.cost;
        }
    };

    priority_queue<State, vector<State>, Compare> pq;
    Journey initial;
    initial.found = true;
    initial.stopIds.push_back(fromStopId);
    pq.push({initial, indexById.at(fromStopId), 0});

    const size_t maxDepth = stops.size();
    const int goal = indexById.at(toStopId);

    while (!pq.empty() && static_cast<int>(results.size()) < maxRoutes) {
        State cur = pq.top();
        pq.pop();

        if (cur.node == goal) {
            results.push_back(cur.journey);
            continue;
        }
        if (cur.journey.stopIds.size() >= maxDepth) continue;

        for (const auto& e : graph[cur.node]) {
            const int nextStopId = stops[e.to].id;
            if (find(cur.journey.stopIds.begin(), cur.journey.stopIds.end(),
                     nextStopId) != cur.journey.stopIds.end()) continue;

            Journey next = cur.journey;
            next.stopIds.push_back(nextStopId);
            next.totalDistance += e.distance;
            next.totalFare += e.fare;
            next.totalMinutes += e.minutes;

            const double cost = mode == "fare" ? next.totalFare :
                                mode == "time" ? next.totalMinutes :
                                                  next.totalDistance;
            pq.push({next, e.to, cost});
        }
    }
    return results;
}

bool Navigator::addStop(const Stop& s) {
    if (s.id <= 0 || s.name.empty() || indexById.count(s.id) ||
        s.latitude < -90 || s.latitude > 90 ||
        s.longitude < -180 || s.longitude > 180) return false;
    stops.push_back(s);
    rebuildGraph();
    return saveData();
}

bool Navigator::updateStop(const Stop& s) {
    if (!indexById.count(s.id) || s.name.empty() ||
        s.latitude < -90 || s.latitude > 90 ||
        s.longitude < -180 || s.longitude > 180) return false;
    stops[indexById.at(s.id)] = s;
    rebuildGraph();
    return saveData();
}

bool Navigator::deleteStop(int id) {
    if (!indexById.count(id)) return false;
    stops.erase(remove_if(stops.begin(), stops.end(),
        [id](const Stop& s) { return s.id == id; }), stops.end());
    routes.erase(remove_if(routes.begin(), routes.end(),
        [id](const Route& r) { return r.from == id || r.to == id; }), routes.end());
    rebuildGraph();
    return saveData();
}

bool Navigator::addRoute(const Route& r) {
    if (r.id <= 0 || r.from == r.to || !indexById.count(r.from) ||
        !indexById.count(r.to) || r.distance <= 0 ||
        r.fare < 0 || r.minutes < 0) return false;
    for (const auto& old : routes) if (old.id == r.id) return false;
    routes.push_back(r);
    rebuildGraph();
    return saveData();
}

bool Navigator::updateRoute(const Route& r) {
    if (!indexById.count(r.from) || !indexById.count(r.to) ||
        r.from == r.to || r.distance <= 0 || r.fare < 0 || r.minutes < 0)
        return false;
    for (auto& old : routes) {
        if (old.id == r.id) {
            old = r;
            rebuildGraph();
            return saveData();
        }
    }
    return false;
}

bool Navigator::deleteRoute(int id) {
    auto it = remove_if(routes.begin(), routes.end(),
        [id](const Route& r) { return r.id == id; });
    if (it == routes.end()) return false;
    routes.erase(it, routes.end());
    rebuildGraph();
    return saveData();
}
