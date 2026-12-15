FROM ubuntu:26.04

ARG DEBIAN_FRONTEND=noninteractive

# Install locale
RUN apt-get update \
    && apt-get install -y --no-install-suggests --no-install-recommends \
    locales \
    && rm -rf /var/lib/apt/lists/* \
    && locale-gen en_US.UTF-8

ENV LANG=en_US.UTF-8
ENV LANGUAGE=en_US:en
ENV LC_ALL=en_US.UTF-8

# Install additional packages
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
    sudo curl ca-certificates \
    build-essential git git-lfs doxygen graphviz \
    clang-format \
    lcov \
    && rm -rf /var/lib/apt/lists/*

# Download Bazel
COPY .bazelversion .bazelversion.sha256 /tmp/
RUN BAZEL_VERSION=$(tr -d '[:space:]' < /tmp/.bazelversion) \
    && curl -fsSL --proto "=https" --tlsv1.2 "https://github.com/bazelbuild/bazel/releases/download/${BAZEL_VERSION}/bazel-${BAZEL_VERSION}-linux-x86_64" -o /usr/local/bin/bazel \
    && sha256sum -c /tmp/.bazelversion.sha256 \
    && chmod +x /usr/local/bin/bazel \
    && rm /tmp/.bazelversion

# Grant sudo rights to the default ubuntu user
RUN usermod -aG sudo ubuntu \
    && echo "ubuntu ALL=(ALL) NOPASSWD:ALL" > /etc/sudoers.d/ubuntu \
    && chmod 0440 /etc/sudoers.d/ubuntu
