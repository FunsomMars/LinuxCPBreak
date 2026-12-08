# carplay 镜像构建环境
#
# 预装 ubi_reader / mtd-utils，避免每次构建都 apt/pip 联网。
# 构建一次后，build_image.sh 会自动复用，构建全程离线。
#
#   docker build -t carplay-builder:1 -f tools/Dockerfile.builder tools/
#
# 需要升级依赖时改本文件并重新 build（或交给 build_image.sh 自动处理）。

FROM debian:bookworm-slim

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
 && apt-get install -y --no-install-recommends \
        mtd-utils \
        python3-pip \
        ca-certificates \
 && pip install --break-system-packages --no-cache-dir ubi_reader \
 && apt-get clean \
 && rm -rf /var/lib/apt/lists/* /root/.cache /tmp/*

# 自检：两个关键工具必须在
RUN ubireader_extract_files --help >/dev/null 2>&1 || true ; \
    command -v mkfs.ubifs && command -v ubinize && command -v ubireader_extract_files

WORKDIR /work
