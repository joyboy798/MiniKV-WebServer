FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    cmake \
    ninja-build \
    gdb \
    valgrind \
    wrk \
    curl \
    git \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work
