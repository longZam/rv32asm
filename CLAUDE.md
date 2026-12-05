# Claude Code Project Instructions

이 프로젝트의 본래 목적, 요구사항 범위, 모듈 소유권, CPUlator 바이너리 호환 규칙, devcontainer 빌드/포매팅 기준은 `PROJECT_BRIEF.md`를 최우선 기준으로 따릅니다.
작업 전 반드시 `PROJECT_BRIEF.md`와 `include/rv32asm_*.h`를 읽고, 지정된 담당 범위(`src/lexer.c`, `src/expr.c`, `src/parser.c`, `src/symtab.c`, `tests/test_frontend.c`) 밖의 파일은 수정하지 마세요.
코드 수정·명령 실행 전에는 항상 의도와 예상 부작용을 한국어로 3~5줄 이상 명시하고, 오류 발생 시 원인 가설을 먼저 수립하세요.
