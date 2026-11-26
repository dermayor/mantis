FROM ubuntu:noble AS builder

RUN apt update && apt install -qy --no-install-recommends \
    git \
    wget \
    ca-certificates \
    doxygen \
    graphviz && \
    rm -rf /var/cache/apt/*

WORKDIR /source

COPY src src
COPY include include
COPY python python
COPY docs docs
COPY CMakeLists.txt CMakeLists.txt
COPY README.md README.md

RUN cd docs/ && wget https://raw.githubusercontent.com/jothepro/doxygen-awesome-css/main/doxygen-awesome.css
RUN doxygen docs/Doxyfile

FROM python:3.9.13

WORKDIR /app
COPY --from=builder /source/docs/html .

ENTRYPOINT ["python3", "-m", "http.server"]