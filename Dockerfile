FROM gcc:14-bookworm AS build
WORKDIR /app
COPY campuspark.c .
RUN gcc -O2 -Wall -Wextra -o campuspark campuspark.c

FROM debian:bookworm-slim
WORKDIR /app
COPY --from=build /app/campuspark ./campuspark
COPY www ./www
COPY data.json ./data.json
COPY parking_records.csv ./parking_records.csv
EXPOSE 8765
CMD ["./campuspark"]
