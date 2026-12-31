# Stage 1: Build minimal Termi-Rex binary
FROM debian:bookworm-slim AS builder

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    ca-certificates \
    cmake \
    git \
    libcurl4-openssl-dev \
    libsqlite3-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . .

RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    && cmake --build build --parallel "$(nproc)"

# Stage 2: Minimal runtime image (only binary + required shared libs)
FROM debian:bookworm-slim AS runtime

RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates \
    libcurl4 \
    libsqlite3-0 \
    && rm -rf /var/lib/apt/lists/*

COPY --from=builder /src/build/bin/app /usr/local/bin/termi-rex

WORKDIR /notes
VOLUME ["/notes", "/root/.config/termi-rex", "/root/.local/share/termi-rex"]

ENTRYPOINT ["termi-rex"]
CMD ["--db", "/notes/notes.db", "--config", "/root/.config/termi-rex/config.json"]
