
FROM gcc:latest

WORKDIR /app

COPY server.c engine.c ./

RUN gcc server.c engine.c -o server

CMD ["./server"]
