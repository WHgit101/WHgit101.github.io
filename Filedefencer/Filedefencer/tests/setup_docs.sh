#!/bin/sh
# 시연용 문서 디렉토리 생성: setup_docs.sh <디렉토리>
#   a/report1..7.pdf, b/memo1..7.docx, c/data1..6.xlsx (모두 텍스트 내용, 낮은 엔트로피)
dir="${1:?사용법: setup_docs.sh <디렉토리>}"
mkdir -p "$dir/a" "$dir/b" "$dir/c" || exit 1
mk() { # mk <하위디렉토리> <이름접두> <확장자> <개수>
    i=1
    while [ "$i" -le "$4" ]; do
        f="$dir/$1/$2$i.$3"
        { echo "$2 $i 문서 본문입니다. 이 파일은 시연용 평문 텍스트입니다."; seq 1 300; } > "$f"
        i=$((i + 1))
    done
}
mk a report pdf 7
mk b memo docx 7
mk c data xlsx 6
echo "setup_docs: $dir 에 파일 20개를 만들었습니다"
