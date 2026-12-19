# filedefencer 빌드 (서비스 + 명령행 도구는 하나의 실행 파일)
#   make        : 파일별 컴파일 (-O2)
#   make fast   : 단일 번역 단위로 한 번에 컴파일 (느린 환경용, -O1)
#   make tools  : 테스트 보조 도구(tests/lockhold) 빌드
#   make clean
CC      ?= gcc
CFLAGS  ?= -O2
CFLAGS  += -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64
LDLIBS  = -lm
SRCS    = main.c cli.c config.c ctl.c daemon.c watch.c events.c window.c score.c entropy.c pattern.c logger.c alert.c \
          quarantine.c release.c lock.c manifest.c signals.c util.c
OBJS    = $(addprefix build/,$(SRCS:.c=.o))

all: filedefencer tools

filedefencer: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDLIBS)

build/%.o: src/%.c src/filedefencer.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c -o $@ $<

fast: src/filedefencer_all.c $(wildcard src/*.c) src/filedefencer.h
	$(CC) -O1 -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -Isrc -o filedefencer src/filedefencer_all.c $(LDLIBS)
	$(CC) -O0 -std=gnu11 -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -o tests/lockhold tests/lockhold.c

tools: tests/lockhold
tests/lockhold: tests/lockhold.c
	$(CC) -O1 -std=gnu11 -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -o $@ $<

PREFIX ?= /usr/local
install: filedefencer
	install -D -m 0755 filedefencer $(DESTDIR)$(PREFIX)/sbin/filedefencer
	install -D -m 0644 packaging/filedefencer.service $(DESTDIR)/etc/systemd/system/filedefencer.service
	install -D -m 0644 packaging/filedefencer.conf.example $(DESTDIR)/etc/filedefencer/filedefencer.conf.example
	@# 이전 설치가 남긴 drop-in(샌드박스 옵션 등)은 226/NAMESPACE 오류의 원인이 되므로 .bak 으로 치운다
	@if [ -z "$(DESTDIR)" ] && [ -d /etc/systemd/system/filedefencer.service.d ]; then \
		mv /etc/systemd/system/filedefencer.service.d /etc/systemd/system/filedefencer.service.d.bak && \
		echo "기존 drop-in 을 filedefencer.service.d.bak 으로 옮겼습니다"; fi
	@if [ -z "$(DESTDIR)" ] && command -v systemctl >/dev/null 2>&1; then systemctl daemon-reload || true; fi
	@echo "설치 완료: sudo systemctl enable --now filedefencer"

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/sbin/filedefencer $(DESTDIR)/etc/systemd/system/filedefencer.service

clean:
	rm -rf build filedefencer tests/lockhold

.PHONY: all fast tools install uninstall clean
