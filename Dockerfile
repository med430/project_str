# AI Smart Airport — the whole project in one Linux image.
# On Windows: only Docker Desktop is needed (see docs/DOCKER.md, or str.cmd).
#
#   docker build -t str-airport .
#   docker run --rm str-airport                      # demo 1 (airport)
#   docker run --rm str-airport ./run_tutorial.sh    # demo 2 (tutorial)
#   docker compose up                                # one container per node

ARG BASE=ubuntu:24.04
FROM ${BASE}

ENV DEBIAN_FRONTEND=noninteractive \
    PYTHONUNBUFFERED=1

# Compiler + Python (skipped if the base image already has them)
RUN (command -v gcc && command -v make && command -v python3) > /dev/null 2>&1 \
 || (apt-get update \
     && apt-get install -y --no-install-recommends build-essential python3 \
     && rm -rf /var/lib/apt/lists/*)

WORKDIR /app
COPY . .

# Files edited on Windows may have CRLF line endings, which break the shell
# scripts and the Makefile: convert them, then build.
RUN find . -type f \( -name '*.sh' -o -name '*.c' -o -name '*.h' -o -name '*.def' \
        -o -name '*.py' -o -name 'Makefile' -o -name '*.csv' -o -name '*.json*' -o -name '*.txt' \) \
        -exec sed -i 's/\r$//' {} + \
 && chmod +x *.sh \
 && make clean && make

CMD ["./run_demo.sh"]
