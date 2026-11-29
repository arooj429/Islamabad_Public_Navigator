ISLAMABAD PUBLIC NAVIGATOR

Files:
- Navigator.h / Navigator.cpp: C++ route engine and data management
- testserver.cpp: HTTP API and server
- frontend/index.html: responsive passenger/admin website
- stops.txt: 30 stop records
- routes.txt: 40 route connections
- httplib.h and json.hpp: keep your existing external header libraries in this folder

BUILD (MSYS2 UCRT64 terminal, from this project folder):
g++ -std=c++17 -O2 -pthread testserver.cpp Navigator.cpp -o testserver.exe -lws2_32

RUN:
./testserver.exe

Open:
http://127.0.0.1:8080

Demo admin password:
ChangeMe-Admin-2026

Before sharing beyond a classroom demo, set IPN_ADMIN_PASSWORD to a strong private password.
This project uses the supplied sample stop/connection data. It is NOT connected to an official
CDA live vehicle-location, service-alert, or verified fare feed. Distances/fares/times are estimates.
The map requires an internet connection for OpenStreetMap tiles and Leaflet CDN assets.
