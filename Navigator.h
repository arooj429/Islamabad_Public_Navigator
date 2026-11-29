#ifndef NAVIGATOR_H
#define NAVIGATOR_H

#include <string>
#include <vector>
#include <map>

struct Stop {
    int id{};
    std::string name;
    std::string area;
    double latitude{};
    double longitude{};
};

struct Route {
    int id{};
    int from{};
    int to{};
    double distance{};
    double fare{};
    int minutes{};
};

struct Journey {
    bool found = false;
    double totalDistance = 0;
    double totalFare = 0;
    int totalMinutes = 0;
    std::vector<int> stopIds;
};

struct Edge {
    int to; // Index in stops, not a stop ID.
    double distance;
    double fare;
    int minutes;
};

class Navigator {
private:
    std::vector<Stop> stops;
    std::vector<Route> routes;
    std::vector<std::vector<Edge>> graph;
    std::map<int, int> indexById;

    void rebuildGraph();

public:
    Navigator();
    void loadData();
    bool saveData() const;

    std::vector<Stop> getStops() const;
    std::vector<Route> getRoutes() const;

    Journey findRoute(int fromStopId, int toStopId,
                      const std::string& mode = "distance") const;

    std::vector<Journey> findAlternativeRoutes(
        int fromStopId, int toStopId, int maxRoutes = 10,
        const std::string& mode = "distance") const;

    bool addStop(const Stop& stop);
    bool updateStop(const Stop& stop);
    bool deleteStop(int stopId);

    bool addRoute(const Route& route);
    bool updateRoute(const Route& route);
    bool deleteRoute(int routeId);
};

#endif
