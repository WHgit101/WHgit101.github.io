# filedefencer 시연 가이드

터미널 1개로 진행합니다. 네 가지 상황(정상 실행, 동시 접근, 잘못된 입력, 실행 중 중단과 복구)을 순서대로 보여 줍니다.
모든 명령은 저장소 최상위 폴더에서 실행합니다.

## 0. 준비 (한 번만)

```bash
make                                    # filedefencer, tests/lockhold 빌드
export PATH="$PWD:$PATH"                # 'filedefencer' 로 바로 실행
export FILEDEFENCER_ROOT=$HOME/fdroot   # 모든 경로를 사용자 폴더로 이동 (root 불필요)
export Q=$FILEDEFENCER_ROOT/var/lib/filedefencer/quarantine
```

> 보호할 폴더와 격리 폴더는 **같은 파일시스템**이어야 합니다(격리가 `rename` 방식). 그래서 시연 폴더는 `/tmp`가 아니라 `$HOME/demo`를 씁니다.
> 설치형(`sudo make install` → `systemctl start filedefencer`)으로 시연하려면 `FILEDEFENCER_ROOT`를 설정하지 말고 모든 명령 앞에 `sudo`를 붙입니다. sudo와 일반 사용자를 섞어 쓰지 마세요.

> **새 터미널을 열었거나 셸을 다시 시작했다면 위 `export` 세 줄을 먼저 다시 실행합니다.** 환경변수가 없으면 `filedefencer`가 `$HOME/fdroot`가 아닌 `/var/lib/filedefencer/...`를 열려다 `Permission denied`가 나고, `$Q`가 비어 `tests/lockhold`는 사용법만 출력하고 끝납니다.

초기화(시연을 다시 할 때마다):

```bash
filedefencer stop 2>/dev/null           # 서비스가 떠 있으면 먼저 중지
rm -rf "$HOME/fdroot" "$HOME/demo"
sh tests/setup_docs.sh $HOME/demo       # 가짜 문서 폴더(하위 폴더 포함) 생성
```

## 시연 1. 정상 실행과 결과 검증 (탐지 → 격리 → 조회 → 해제)

```bash
filedefencer status                     # 중지됨 (inactive)
filedefencer start                      # 서비스를 시작했습니다 (pid N, 보호 규칙 0개)
filedefencer add $HOME/demo             # 보호 규칙 추가 ... (감시 디렉토리 4개)
sh tests/sim_ransom.sh $HOME/demo 20    # 랜섬웨어 흉내: 덮어쓰기 + .locked + 노트
sleep 3                                 # 격리가 끝날 때까지 잠시 대기
filedefencer status                     # 현재 등급 DANGER (점수 95), 격리 23건
filedefencer list | wc -l               # 8 이상(헤더 포함)이어야 시연 2를 할 수 있음
filedefencer log -n 100 | grep -E "WARN|DANGER|QUAR   id=1 "
filedefencer list | head -4             # 격리 목록 (QUARANTINED)
filedefencer release 1                  # 격리 해제 완료 (원래 경로·권한)
filedefencer release 1; echo $?         # 이미 해제된 id → 종료 코드 4
```

**확인할 것**: WARN(32점) → DANGER(61점) 전환, 최고 95점, 격리 23건, 원래 폴더에 `.locked` 없음, 해제 후 같은 id는 거부.

## 시연 2. 동시 접근 (레코드 잠금)

사전 조건: 시연 1을 마친 상태에서 격리 기록이 7개 이상 있어야 합니다(`filedefencer list | wc -l`이 8 이상). 기록이 없으면 `없는 id입니다` 오류가 나고 `lockhold`가 잠글 대상이 없어 `list`가 기다리지 않습니다. 그럴 때는 위 초기화부터 시연 1을 다시 하세요.

```bash
tests/lockhold $Q 2 4 &                 # 격리 기록 2번을 4초간 잠근다
time filedefencer list | head -3        # 잠금이 풀릴 때까지 기다렸다가 출력 (약 3~4초)
sleep 4
for i in 1 2 3 4 5; do filedefencer release $((i+2)) & done; wait   # 5개를 동시에 해제
filedefencer list | tail -n +2 | awk '{print $2}' | sort | uniq -c
```

**확인할 것**: `list`가 잠금 동안 대기, 동시 `release` 5개 후에도 기록이 깨지지 않고 `RELEASED 6 / QUARANTINED 17`.

## 시연 3. 잘못된 입력 (종료 코드)

```bash
filedefencer bogus; echo $?             # 1  알 수 없는 명령
filedefencer policy warn 0; echo $?     # 1  범위 밖 값
filedefencer policy warn 70; echo $?    # 1  warn 이 danger(60)보다 큼
filedefencer add /no/such/dir; echo $?  # 2  없는 경로
filedefencer add /etc/hostname; echo $? # 2  디렉토리가 아님
filedefencer add /dev/shm; echo $?      # 2  다른 파일시스템 (해결 방법을 안내)
filedefencer start; echo $?             # 3  이미 실행 중 (기존 pid 안내)
filedefencer release 999; echo $?       # 4  없는 id
filedefencer stop                       # 서비스를 중지했습니다
filedefencer reload; echo $?            # 5  서비스가 실행 중이 아님
```

**확인할 것**: 오류마다 원인 메시지와 구분되는 종료 코드(1~5), 실행 중인 서비스와 파일은 영향받지 않음.

## 시연 4. 실행 중 중단과 복구

```bash
rm -rf $FILEDEFENCER_ROOT $HOME/demo && sh tests/setup_docs.sh $HOME/demo
filedefencer add $HOME/demo
FILEDEFENCER_CRASH_AT=after_rename filedefencer start   # 시험용: 첫 격리의 rename 직후 강제 종료
sh tests/sim_ransom.sh $HOME/demo 8
filedefencer status | head -1           # 중지됨 (inactive)  ← 서비스가 죽었다
ls $HOME/demo/a | grep locked | head -3 # report1 은 이미 격리 폴더로 이동됨
filedefencer start                      # 재시작 → 장부와 실제 파일을 대조해 복구
filedefencer list | head -3             # id=1 QUARANTINED
filedefencer log -n 20 | grep "manifest 점검"
filedefencer stop
```

**확인할 것**: 로그의 `원본 없음·격리본 있음 ... -> QUARANTINED`. (이동 전에 죽이려면 `FILEDEFENCER_CRASH_AT=after_pending` → `ABORTED`로 복구)

## 보충 시연 (시간이 되면)

- **정책 변경 (서비스 중단 없이)**: `filedefencer mode monitor` → `sim_ransom.sh` 실행 시 탐지만 되고 격리 0건 → `filedefencer mode enforce`
- **정상 대량 작업**: `sh tests/make_src_tar.sh && tar xf /tmp/src.tar -C $HOME/demo` → 점수 30(WARN)에서 멈추고 격리 0건
- **systemd** (설치형. `FILEDEFENCER_ROOT`를 해제하고 `/var/tmp` 아래 폴더를 보호):
  ```bash
  unset FILEDEFENCER_ROOT
  sudo make install                          # 실행 파일·유닛 설치, daemon-reload
  sudo systemctl enable filedefencer         # 부팅할 때 자동 시작 등록
  sudo systemctl start filedefencer
  sudo systemctl status filedefencer         # active (running), Main PID
  sudo filedefencer status                   # 같은 pid의 서비스가 응답
  mkdir -p /var/tmp/sd/docs && sudo filedefencer add /var/tmp/sd/docs
  sudo systemctl stop filedefencer
  sudo systemctl disable filedefencer        # 자동 시작 해제 (시연 후 정리)
  ```
  `enable`은 부팅 시 자동 시작만 등록하고 지금 바로 시작하지는 않으므로 `start`를 따로 실행합니다. `/tmp`는 별도 파일시스템이라 `add`가 거부됩니다(설계된 동작).
- **자동 시험 30개**: `sh tests/run_tests.sh` (약 5~6분, root 불필요)

## 정리

```bash
filedefencer stop 2>/dev/null; rm -rf $FILEDEFENCER_ROOT $HOME/demo
```
