# syntax=docker/dockerfile:1.6
FROM --platform=$BUILDPLATFORM alpine:3.20 AS build
ARG TARGETARCH

RUN apk add --no-cache \
        build-base \
        libx11-dev libx11-static \
        libxcb-dev libxcb-static \
        libxau-dev \
        libxdmcp-dev
        
WORKDIR /src
COPY pwdg.c .

RUN cc -O2 -static -o pwdg pwdg.c -lX11 -lxcb -lXau -lXdmcp && \
    strip pwdg

# Final stage: just the binary, so `--output` extracts it cleanly.
FROM scratch AS export
COPY --from=build /src/pwdg /pwdg