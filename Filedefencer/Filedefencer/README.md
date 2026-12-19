# filedefencer

**Linux 실시간 파일 행위 분석 기반 악성 활동 탐지 및 대응 서비스** — 시스템프로그래밍 텀프로젝트, 박원호 (2024100529)

랜섬웨어 같은 파일 행위(짧은 시간의 대량 덮어쓰기·이름 변경·랜섬 노트 생성)를 `inotify`로 실시간 분석해 위험도를 점수화하고, 위험하면 의심 파일을 격리하는 **백그라운드 서비스**입니다.
`ufw`/`iptables`처럼 `start·stop·status`, 규칙 `add·delete`, 정책 `mode·policy·logging`, `reload`, `log` 명령으로 제어하고, 설정은 파일에 저장되어 재시작 후에도 유지됩니다.
격리한 파일은 `list`로 조회하고 `release`로 원래 경로·권한으로 복원합니다. 데이터베이스는 사용하지 않습니다.

## 실행 환경

| 항목 | 내용 |
|---|---|
| 운영체제 | Linux (개발·시험: Ubuntu 26.04) |
| 언어 | C (GNU C11, gcc), 외부 라이브러리 없음 (glibc, libm) |
| 빌드 도구 | make, gcc |
| 서비스 관리 | systemd 유닛 제공(선택), 또는 `filedefencer start` |

필요한 패키지 설치: `sudo apt install build-essential`

## 실행 절차

저장소 최상위 폴더에서 아래 명령을 그대로 복사해 실행합니다. (root 없이 동작하도록 모든 경로를 `$HOME/fdroot`로 옮겨 실행합니다.)
저장소 링크: https://github.com/WHgit101/WHgit101.github.io 

```bash
make                                             # 1. 빌드 → ./filedefencer, tests/lockhold
export PATH="$PWD:$PATH"                         # 2. 'filedefencer' 로 실행
export FILEDEFENCER_ROOT=$HOME/fdroot            #    (설치형으로 쓰면 이 줄 생략, 명령 앞에 sudo)
sh tests/setup_docs.sh $HOME/demo                # 3. 시험용 문서 폴더 생성
filedefencer start                               # 4. 서비스 시작
filedefencer add $HOME/demo                      # 5. 보호 규칙 추가
filedefencer status verbose                      # 6. 상태 확인
sh tests/sim_ransom.sh $HOME/demo 20             # 7. 랜섬웨어 흉내 → 탐지·격리
sleep 3                                          #    격리가 끝날 때까지 잠시 대기
filedefencer status; filedefencer list | head    # 8. 결과 확인 (list | wc -l 이 8 이상이면 정상)
filedefencer stop                                # 9. 서비스 중지
```

> 새 터미널을 열었다면 `export` 두 줄을 다시 실행하세요. `FILEDEFENCER_ROOT`가 없으면 `/var/lib/filedefencer`를 열려다 Permission denied가 납니다. 다시 처음부터 하려면 `filedefencer stop; rm -rf "$HOME/fdroot" "$HOME/demo"` 후 3번부터 반복합니다.

> 보호 폴더와 격리 폴더는 같은 파일시스템이어야 합니다(격리가 `rename` 방식). Ubuntu의 `/tmp`는 별도 파일시스템이므로 보호 폴더로 쓰지 말고 `$HOME` 또는 `/var/tmp` 아래를 사용하세요.

### 명령 요약

| 명령 | 설명 |
|---|---|
| `start` / `stop` / `restart` / `reload` | 서비스 제어 (`reload`는 설정 파일 다시 읽기) |
| `status [verbose]` | 서비스·등급·정책·규칙 상태 (중지 상태에서도 동작) |
| `add <폴더>` / `delete <번호\|폴더>` | 보호 규칙 추가·삭제 (재귀 감시) |
| `mode enforce\|monitor` | 위험 시 격리 / 탐지만 |
| `policy warn\|danger\|window <값>` | 경고·위험 점수 기준, 시간 창(초) |
| `logging low\|high` | 로그 수준 |
| `log [-n N] [-f]` | 로그 보기 |
| `list` / `release <id>` | 격리 목록 / 격리 해제 |

종료 코드: 0 정상, 1 사용법·입력 오류, 2 실행 오류, 3 이미 실행 중, 4 격리 해제 불가, 5 서비스가 실행 중이 아님

### systemd로 설치해서 쓰기 (선택)

```bash
sudo make install && sudo systemctl start filedefencer
sudo filedefencer add /var/tmp/sd      # 설치형 격리 경로(/var/lib)와 같은 파일시스템의 폴더
sudo filedefencer status verbose
sudo systemctl stop filedefencer
```

## 시연에서 보여 준 상황과 실행 방법

자세한 명령과 확인할 점은 [`docs/박원호_demo.md`](docs/박원호_demo.md)에 있습니다.

| 상황 | 내용 | 실행 |
|---|---|---|
| 정상 실행과 결과 검증 | 탐지(WARN 32 → DANGER 61) → 격리 23건 → 조회·해제 | 시연 1 |
| 동시 접근 | 기록 잠금 중 `list` 대기, `release` 5개 동시 실행 | 시연 2 (`tests/lockhold`) |
| 잘못된 입력 | 오류별 메시지와 종료 코드 1~5, 중복 start 거부 | 시연 3 |
| 실행 중 중단과 복구 | 격리 도중 강제 종료 → 재시작 시 장부 점검·자동 복구 | 시연 4 (`FILEDEFENCER_CRASH_AT`) |

## 시연 동영상

시연 동영상 링크: https://youtu.be/6ojMABq1bUY 자동 테스트 검증
https://youtu.be/_Ls00KpPoWE 시연 1
https://youtu.be/AHz9DHPiD_Y 시연 2
https://youtu.be/Cm3zlV05BTI 시연 3
https://youtu.be/RFJRFQtIuGI 시연 4
https://youtu.be/R4mxL1SncIs systemd 이용 설치

## 자동 시험

```bash
sh tests/run_tests.sh            # 전체 30개 (약 5~6분, root 불필요)
sh tests/run_tests.sh 07 14      # 일부만
```

결과는 `/tmp/fd-test-results.txt`에 기록됩니다. 21번(감시 한도 초과, 선택)은 root 권한이 필요해 일반 사용자로는 SKIP이며 제출 명세서에서 제외했습니다. 나머지 29개는 통과했습니다.

## 저장소 구성

```
README.md
docs/        박원호_user-scenario.md, 박원호_spec.xlsx, 박원호_report.tex/.pdf, 박원호_demo.md, images/
slides/      발표자료 (PDF, PPTX)
src/         C 소스 (cli, config, ctl, daemon, main, events, watch, window, score, entropy, pattern,
             quarantine, manifest, release, lock, signals, logger, alert, util)
tests/       자동 시험(run_tests.sh), 시연 보조(setup_docs.sh, sim_ransom.sh, lockhold.c, alert.sh)
packaging/   systemd 유닛, 설정 예시
Makefile
```

## 문서

- 요구사항·시나리오·UML: [`docs/박원호_user-scenario.md`](docs/박원호_user-scenario.md)
- 명세서(요구사항/기능/함수/테스트): [`docs/박원호_spec.xlsx`](docs/박원호_spec.xlsx)
- 최종 보고서: [`docs/박원호_report.pdf`](docs/박원호_report.pdf)
