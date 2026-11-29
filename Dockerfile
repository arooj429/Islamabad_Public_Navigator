
FROM gcc:14-bookworm

WORKDIR /app

COPY . .

RUN mkdir -p frontend && \
    cp index.html frontend/index.html && \
    g++ -std=c++17 -O2 -pthread \
    testserver.cpp Navigator.cpp \
    -o navigator

EXPOSE 10000

CMD ["./navigator"]
