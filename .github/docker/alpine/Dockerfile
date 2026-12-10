FROM docker.io/alpine:latest

RUN apk update
RUN apk add --no-cache cmake \
    make \
    build-base \
    python3-dev \
    boost-dev \
    sdl2-dev \
    freetype-dev \
    openal-soft-dev \
    glew-dev \
    libogg-dev \
    libvorbis-dev \
    ccache
RUN apk add --no-cache -X http://dl-cdn.alpinelinux.org/alpine/edge/testing godot

