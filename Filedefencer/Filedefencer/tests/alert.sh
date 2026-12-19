#!/bin/sh
# 알림 훅 예시: filedefencer 가 DANGER 에서 실행하며 환경변수로 상황을 전달한다.
echo "[$(date +%H:%M:%S)] level=$FILEDEFENCER_LEVEL score=$FILEDEFENCER_SCORE dir=$FILEDEFENCER_DIR" >> /tmp/fd-alert.out
sleep 1
exit 0
