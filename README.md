# rv32asm — RV32I + M + Zicsr 어셈블러

> **시스템 소프트웨어 과제: 최소 기능 RV32IM 어셈블러 만들기**  
> C23(CMake + Ninja)으로 구현한 단일 파일 RV32I + M + Zicsr 어셈블러로, **CPUlator `rv32-de10-lite`** 환경에서 그대로 실행 가능한 raw binary(`.bin`)를 생성합니다.

---

## 목차
1. [과제 제출 정보 및 AI 사용 여부](#1-과제-제출-정보-및-ai-사용-여부)
2. [저장소 구조 및 파일·문서 안내](#2-저장소-구조-및-파일문서-안내)
3. [빌드, 실행, 테스트 및 CPUlator 로드 방법](#3-빌드-실행-테스트-및-cpulator-로드-방법)
4. [어셈블러 동작 디테일](#4-어셈블러-동작-디테일)
5. [AI 활용 내역 및 초기 생성·검증 프롬프트](#5-ai-활용-내역-및-초기-생성검증-프롬프트)
6. [개발·검증 과정 및 발생 에러·수정 이력 (과정 문서)](#6-개발검증-과정-및-발생-에러수정-이력-과정-문서)
7. [최종 검증 결과 (결과 문서)](#7-최종-검증-결과-결과-문서)

---

## 1. 과제 제출 정보 및 AI 사용 여부

- **과제 형태**: 개인 과제
- **구현 언어 / 빌드 환경**: C23 (`CMAKE_C_STANDARD 23`), CMake, Ninja, Dev Container (Ubuntu 24.04, GCC 13.3, `clangd`/`clang-format` 22)
- **AI 사용 여부**: **사용함**
  - AI 에이전트(Antigravity 기반 설계·구현·QA 워크플로우)를 활용해 모듈 계약 설계, Frontend/Backend 구현, 단위·통합 테스트 작성 및 코드 감사를 수행했습니다.
  - 과제 기준(**"AI를 쓰는 경우엔, 예제의 내용이 모두 돌아야 함 — 구현하지 않아도 되는 부분 포함"**)에 따라, 제공된 4개 예제(`asm_example1~4.s`)를 **단 한 줄도 수정하지 않고 원문 그대로** 어셈블하여 CPUlator 기준 바이너리(`*.cpulator.bin`)와 바이트 단위 100% 일치를 달성했습니다.
- **동작 동영상 링크** *(예제 4개 중 2종 어셈블 → CPUlator 로드 및 실행 과정)*:
  - 🔗 *(https://youtu.be/EdtkU6HHvas)*

---

## 2. 저장소 구조 및 파일·문서 안내

이 저장소의 각 문서와 소스·테스트·예제 파일이 어떤 역할을 하는지 정리한 맵입니다.

```text
rv32asm/
├── README.md                  # [종합 문서] 프로젝트 개요, 동작 디테일, AI 프롬프트, 과정/오류 수정 기록, 최종 검증 결과
├── PROJECT_BRIEF.md           # [설계 기준서(SSOT)] 프로젝트 목표, CPUlator 실측 호환 규칙, 모듈 소유권 및 완료 기준
├── AGENTS.md / CLAUDE.md      # [에이전트 작업 지침] AI 워커용 코딩 규칙 및 담당 모듈 경계 안내
├── CMakeLists.txt             # C23 빌드 설정 (rv32asm_core 정적 라이브러리, program CLI, CTest 자동 등록)
├── .clang-format / .clangd    # C 코드 스타일(Google 기반 4칸 들여쓰기, Allman 중괄호) 및 LSP 설정
├── .devcontainer/             # 재현 가능한 Linux C23 빌드·테스트·포매팅용 Dev Container 환경
├── include/                   # [공용 계약 헤더] Frontend-Backend 인터페이스 및 IR 타입 정의
│   ├── rv32asm_types.h        #   SectionKind, Symbol, Operand, IrItem, AsmProgram 공용 데이터 구조
│   ├── rv32asm_frontend.h     #   심볼 테이블, 레지스터/CSR 파서, 상수 수식 평가기, 어셈블리 파서 API
│   └── rv32asm_backend.h      #   6종 포맷 인코더, 명령어 인코더, 고정점 레이아웃, 바이너리 생성/파일 어셈블 API
├── src/                       # [어셈블러 구현 소스]
│   ├── frontend_internal.h    #   Frontend 내부 공용 문자열/렉서 헬퍼 선언
│   ├── symtab.c               #   AsmProgram·SymbolTable 수명주기 및 5종 미리 정의 심볼 초기화
│   ├── lexer.c                #   주석 제거, 괄호·따옴표 인식 피연산자 분리, 문자/문자열 이스케이프 디코더
│   ├── expr.c                 #   C 우선순위 기반 64비트 상수·심볼 수식 평가기
│   ├── parser.c               #   레지스터/CSR 파싱, 다중 라벨, 11종 지시어, 메모리 피연산자 및 IR 생성기
│   ├── encoder.c              #   R/I/S/B/U/J 인코더, 56개 CPU 명령어 + 가상 명령어, 범위/정렬 검증
│   ├── layout.c               #   Pass 1 섹션 배치(.text→.data→.bss) 및 고정점 `la` 릴랙세이션 엔진
│   ├── assembler.c            #   Pass 2 리틀엔디언 raw binary 생성, 선택적 `.lst` 출력, 오류 시 `.bin` 정리
│   └── main.c                 #   CLI 진입점 (`./build/program <prog.s>`)
├── tests/                     # [단위 및 E2E 테스트 스위트] (CTest 자동 등록)
│   ├── test_frontend.c        #   심볼 테이블, 레지스터/CSR, 수식 평가기, 파서·지시어·오류 단위 테스트
│   ├── test_backend.c         #   6종 인코더, 56개 명령어, 가상 명령어, `li`/`la` 레이아웃, 오류 검출 단위 테스트
│   └── test_e2e.c             #   CPUlator 예제 4종 E2E 바이트 비교 및 오류 시 `.bin` 미생성/잔존 제거 테스트
└── examples/                  # [검증용 과제 예제 4종 및 CPUlator 기준 바이너리]
    ├── asm_example1/          #   예제 1: 스톱워치 (HEX, KEY, 인터벌 타이머, 인터럽트) — 632 B
    ├── asm_example2/          #   예제 2: 반응 속도 측정기 (mtime, KEY, HEX, JTAG UART) — 740 B
    ├── asm_example3/          #   예제 3: 공 튀기기 (VGA 픽셀/문자 버퍼, 더블 버퍼링, vsync, SW, KEY) — 808 B
    └── asm_example4/          #   예제 4: 간단한 명령 해석기 (JTAG UART, LEDR, HEX, 타이머) — 2268 B
```

### 문서 역할 구분
| 문서 | 구분 | 포함 내용 |
| --- | --- | --- |
| [`README.md`](./README.md) | **종합 안내 / 과정·결과 문서** | 파일 구조 안내, 빌드·실행법, 어셈블러 동작 원리, AI 초기 생성·검증 프롬프트, 검증·오류 수정 이력, 최종 검증 결과 |
| [`PROJECT_BRIEF.md`](./PROJECT_BRIEF.md) | **설계 기준서 (SSOT)** | CPUlator `rv32-de10-lite` 실측 역어셈블 호환 규칙, 지원 명령어·지시어·문법 범위, 모듈 경계, 완료 기준 |
| [`AGENTS.md`](./AGENTS.md) / [`CLAUDE.md`](./CLAUDE.md) | **에이전트 작업 규약** | AI 워커의 사전 의도·부작용 서술 원칙, 오류 원인 가설 수립 원칙, 파일 소유권 규칙 |

---

## 3. 빌드, 실행, 테스트 및 CPUlator 로드 방법

### 3.1 빌드 및 테스트 (CMake + Ninja)
```bash
# 빌드 설정 및 컴파일
cmake -B build -S . -G Ninja
cmake --build build -j$(nproc)

# 전체 단위·통합 테스트 실행
ctest --test-dir build --output-on-failure -V
```

### 3.2 어셈블러 CLI 실행
```bash
./build/program <path/to/prog.s>
```
- **정상 어셈블 시**: 현재 터미널 작업 디렉터리(`getcwd`)에 입력 파일 basename에서 마지막 확장자만 제거한 `<name>.bin` raw binary를 생성하고 종료 코드 `0`을 반환합니다.
  ```bash
  # 예: 현재 작업 디렉터리에 asm_example1.bin 생성
  ./build/program examples/asm_example1/asm_example1.s
  ```
- **오류 발생 시**: 줄 번호와 오류 사유를 `stderr`에 출력하고 종료 코드 `1`을 반환하며, `.bin` 파일을 생성하지 않습니다(동명의 기존 `.bin` 파일이 남아 있더라도 제거하여 불완전·구버전 바이너리 잔존을 방지합니다).

### 3.3 코드 포매팅 검증
```bash
clang-format --dry-run --Werror include/*.h src/*.c src/*.h tests/*.c
```

### 3.4 CPUlator (`rv32-de10-lite`) 로드 및 실행 방법
1. [CPUlator RV32 DE10-Lite](https://cpulator.01xz.net/?sys=rv32-de10-lite)에 접속합니다.
2. 상단 메뉴 **File → Load/Save Memory...** 선택 후 아래와 같이 설정합니다.
   - **Format**: `Raw`
   - **Element size**: `1 byte`
   - **Start address (hex)**: `0` (`0x00000000`)
   - **Load from file...**: 생성된 `asm_example*.bin` 파일 선택
3. **Registers** 패널에서 `pc`를 `00000000`으로 설정한 뒤 **Continue (F3)** 로 실행합니다.

> **참고 (`TEXT_START` 주소 기준)**:  
> 과제 슬라이드(3·24쪽)에는 로드 주소 예시로 `0x00010000`이 안내되어 있으나, 실제 CPUlator `rv32-de10-lite` 내장 어셈블러로 `examples/asm_example1~4/*.s`를 컴파일해 덤프한 기준 바이너리(`*.cpulator.bin`)는 `TEXT_START = 0x00000000` 기준으로 링크되어 있습니다(특히 `.data` 주소가 `0x000..0x7FF`일 때 GNU `ld`가 `la`를 `addi rd, x0, addr`로 릴랙스함). 본 어셈블러는 기준 바이너리(`*.cpulator.bin`)와의 **100% 바이트 단위 호환**을 최우선으로 `RV32_DEFAULT_TEXT_START = 0x00000000`을 기본값으로 사용합니다. (`AsmProgram.text_start`를 변경하면 임의의 시작 주소로도 동일하게 레이아웃·인코딩됩니다.)

---

## 4. 어셈블러 동작 디테일

### 4.1 전체 파이프라인 아키텍처
본 어셈블러는 **Frontend(렉싱·수식 평가·파싱 → IR 생성)** 와 **Backend(고정점 Pass 1 레이아웃 → Pass 2 32비트 인코딩 및 raw binary 출력)** 로 명확히 분리되어 있습니다.

```mermaid
flowchart LR
    SRC["입력 어셈블리 (.s)"] --> LEX["Lexer (src/lexer.c)\n주석 제거 · 피연산자 분리 · 이스케이프"]
    LEX --> PARSER["Parser (src/parser.c)\n라벨 · 11종 지시어 · 레지스터/CSR · IR 생성"]
    EXPR["Expr Evaluator (src/expr.c)\nC 우선순위 64비트 상수/심볼 수식"] <--> PARSER
    SYMTAB["SymbolTable (src/symtab.c)\n라벨 · .equ · 미리 정의 심볼 5종"] <--> PARSER
    PARSER --> IR["AsmProgram (IR 스트림)"]
    IR --> LAYOUT["Pass 1: Layout (src/layout.c)\n.text → .data → .bss 배치\n고정점 반복 la 릴랙세이션"]
    LAYOUT --> ENCODE["Pass 2: Encoder (src/encoder.c)\nR/I/S/B/U/J 인코딩 · 범위/정렬 검증"]
    ENCODE --> EMIT["Binary Emitter (src/assembler.c)\n리틀엔디언 text || data 버퍼 생성"]
    EMIT --> BIN["출력 raw binary (.bin)\n(선택: .lst 리스팅)"]
```

### 4.2 메모리 배치 및 미리 정의 심볼 5종
- **섹션 누적**: `.text`, `.data`, `.bss`가 소스 중간에 여러 번 번갈아 등장하더라도 각 섹션별 스트림에 등장 순서대로 이어 붙입니다. 파일 첫 줄에 섹션 지시어가 없으면 `.text`로 시작합니다.
- **연속 배치 (CPUlator 실측 호환)**: `.text`는 `TEXT_START`(`0x00000000`)에서 시작하고, `.data`는 `.text` 끝 직후에 **추가 16바이트 패딩 없이 연속 배치**됩니다(`.align k` 지시어만 `2^k` 바이트 경계로 0 패딩 적용).
- **`.bss` 처리**: 크기 및 심볼 주소만 계산하고 출력 `.bin` 파일에는 기록하지 않습니다.
- **미리 정의 심볼 5종** (`SYM_PREDEFINED`, `li`/`la`/`.word` 등에서 라벨·상수처럼 참조 가능):
  | 심볼 | 기본/계산 값 | 설명 |
  | --- | --- | --- |
  | `TEXT_START` | `0x00000000` | `.text` 시작(로드) 주소 |
  | `_data_start` | `TEXT_START + text_size` | `.data` 시작 주소 |
  | `_bss_start` | `_data_start + data_size` | `.bss` 시작 주소 |
  | `_bss_end` | `_bss_start + bss_size` | `.bss` 끝 주소 |
  | `_stack_top` | `0x00040000` | 기본 스택 최상단 주소 |

### 4.3 6종 인코딩 포맷 (`src/encoder.c`)
모든 명령어는 32비트 리틀엔디언으로 출력되며, `rv32_encode_{r,i,s,b,u,j}`가 각 포맷의 비트 배치를 수행합니다.

| 포맷 | 비트 배치 `[31:0]` | 즉시값 범위 및 제약 |
| --- | --- | --- |
| **R-type** | `funct7[31:25] \| rs2[24:20] \| rs1[19:15] \| funct3[14:12] \| rd[11:7] \| opcode[6:0]` | 즉시값 없음 |
| **I-type** | `imm[11:0][31:20] \| rs1[19:15] \| funct3[14:12] \| rd[11:7] \| opcode[6:0]` | 부호 있는 12비트 (`-2048..2047`), shift는 `shamt` `0..31` |
| **S-type** | `imm[11:5][31:25] \| rs2[24:20] \| rs1[19:15] \| funct3[14:12] \| imm[4:0][11:7] \| opcode[6:0]` | 부호 있는 12비트 (`-2048..2047`) |
| **B-type** | `imm[12][31] \| imm[10:5][30:25] \| rs2[24:20] \| rs1[19:15] \| funct3[14:12] \| imm[4:1][11:8] \| imm[11][7] \| opcode[6:0]` | PC 상대 오프셋 `-4096..4094`, **짝수 필수** |
| **U-type** | `imm[31:12][31:12] \| rd[11:7] \| opcode[6:0]` | 20비트 상수 (`-0x80000..0xFFFFF`) |
| **J-type** | `imm[20][31] \| imm[10:1][30:21] \| imm[11][20] \| imm[19:12][19:12] \| rd[11:7] \| opcode[6:0]` | PC 상대 오프셋 `-1048576..1048574`, **짝수 필수** |

### 4.4 지원 명령어 · 가상 명령어 · 지시어 · 문법

#### CPU 명령어 56개 (RV32I 40 + M 8 + Zicsr/특권 8)
- **R-type (18)**: `add`, `sub`, `sll`, `slt`, `sltu`, `xor`, `srl`, `sra`, `or`, `and`, `mul`, `mulh`, `mulhsu`, `mulhu`, `div`, `divu`, `rem`, `remu`
- **I-type ALU & Shift (9)**: `addi`, `slti`, `sltiu`, `xori`, `ori`, `andi`, `slli`, `srli`, `srai`
- **I-type Load & JALR (6)**: `lb`, `lh`, `lw`, `lbu`, `lhu` (메모리 `imm(rs1)`에서 `imm` 생략 시 `0`), `jalr` (`jalr rs1`, `jalr rd, rs1`, `jalr rd, imm(rs1)`, `jalr rd, rs1, imm` 4가지 폼 모두 지원)
- **S-type Store (3)**: `sb`, `sh`, `sw`
- **B-type Branch (6)**: `beq`, `bne`, `blt`, `bge`, `bltu`, `bgeu`
- **U / J / System (6)**: `lui`, `auipc`, `jal` (2-op `jal rd, label` 및 1-op `jal label`→`rd=ra`), `ecall` (`0x00000073`), `ebreak` (`0x00100073`), `fence` (`0x0FF0000F`, 인자 없음)
- **CSR / Privileged (8)**: `csrrw`, `csrrs`, `csrrc`, `csrrwi`, `csrrsi`, `csrrci`, `mret` (`0x30200073`), `wfi` (`0x10500073`)
- **지원 CSR 이름 (9종) + 숫자 주소 (`0x000..0xFFF`)**: `mstatus`(`0x300`), `mie`(`0x304`), `mtvec`(`0x305`), `mscratch`(`0x340`), `mepc`(`0x341`), `mcause`(`0x342`), `mtval`(`0x343`), `mip`(`0x344`), `mhartid`(`0xF14`)

#### 가상 명령어 (과제 20종 + 예제 사용 표준 RISC-V 가상 명령어)
- **상수·주소·이동·연산**: `li`, `la`, `mv`, `nop`, `not`, `neg`
- **점프·호출·복귀**: `j`, `jr`, `jal label` (`jal ra, label`), `call` (`jal ra, label`), `ret` (`jalr x0, 0(ra)`)
- **조건 분기**: `beqz`, `bnez`, `blez`, `bgez`, `bltz`, `bgtz`, `bgt`, `ble`, `bgtu`, `bleu`
- **비교·설정**: `seqz`, `snez`, `sltz`, `sgtz`
- **CSR 축약**: `csrr`, `csrw`, `csrs`, `csrc`, `csrsi`, `csrci`, `csrwi`

#### `li` 확장 및 `la` 고정점(Fixed-Point) 릴랙세이션 알고리즘 (CPUlator 동일)
1. **`li rd, imm`**:
   - `-2048 <= (int32_t)imm <= 2047` → `addi rd, x0, imm` (1명령, 4B)
   - 그 외: `hi = ((uint32_t)imm + 0x800U) >> 12`, `lo = (int32_t)((uint32_t)imm - (hi << 12))`
     - **`lo == 0`** → `lui rd, hi` 단독 생성 (1명령, 4B — 예: `0x04000000`, `0xFF202000`, `0x50000`, `0x8000`)
     - **`lo != 0`** → `lui rd, hi` + `addi rd, rd, lo` (2명령, 8B)
2. **`la rd, symbol` 고정점 반복 레이아웃 (`src/layout.c`)**:
   - GNU `ld --relax`와 동일하게 모든 `la`를 초기 비릴랙스 상태(`8B`, `auipc + addi`)로 시작합니다.
   - 각 반복(최대 64회)마다 `.text` → `.data` → `.bss` 주소를 재계산하고 미리 정의 심볼 5종을 갱신합니다.
   - `la` 대상이 **`.data` 또는 `.bss` 섹션 라벨**이고 계산된 주소가 **`-2048 <= addr <= 2047` (`0x000..0x7FF`)** 이면 `la_relaxed = true`로 전환하여 **`addi rd, x0, addr` (1명령, 4B)** 로 릴랙스합니다.
   - `.text` 섹션 라벨(예: `HANDLER`)이나 주소가 `>= 2048`인 `.data` 라벨(예: `asm_example4.s` 후반 문자열)은 **`auipc rd, hi` + `addi rd, rd, lo` (2명령, 8B)** 를 유지합니다.
   - 크기가 단조 비증가(8B → 4B)하므로 진동 없이 유한 회수 내에 고정점으로 수렴합니다(`asm_example4.s`의 경계 `0x800` 부근 연쇄 릴랙세이션까지 CPUlator와 정확히 일치).

#### 지시어 11종 및 소스 문법·상수 수식
- **지시어**: `.text`, `.data`, `.bss`, `.globl`/`.global`, `.equ` (재정의 금지), `.byte` (`-128..255`), `.half` (`-32768..65535`), `.word` (32비트 정수/라벨/`.equ`), `.ascii`, `.asciz`, `.space` (선택적 fill 지원, `.bss`에서는 0만 허용), `.align k` (`2^k` 바이트 0 패딩)
- **문법 및 수식 (`src/lexer.c`, `src/expr.c`)**:
  - 주석 `#` (문자열 `"..."` 및 문자 리터럴 `'...'` 내부의 `#`·`,` 보호)
  - 다중 라벨(`L1: L2: addi ...`), 라벨+명령어/지시어 동시 기술, CRLF/LF 개행 지원
  - 레지스터 `x0`~`x31` 및 ABI 이름(`zero`, `ra`, `sp`, `gp`, `tp`, `t0`~`t6`, `s0`~`s11`, `a0`~`a7`, `fp`=`s0`)
  - 10진 / `0x` 16진 / `0b` 2진 / 문자 리터럴(`'A'`, `'0'`, `' '`, `'\r'`, `'\n'`, `'\t'`, `'\b'`, `'\0'`, `'\\'`, `'\''`, `'\xHH'`)
  - C 우선순위 기반 64비트 상수·심볼 수식 평가: 괄호 `( )`, 단항 `+ - ~`, `* / %`, `+ -`, `<< >>`, `&`, `^`, `|`  
    → 예제 내 `(1 << IRQ_TIMER) | (1 << IRQ_KEY)`, `0x80000000 | IRQ_TIMER`, `SCREEN_H * 512 / 4`, `-'0'`, `-'a' + 10` 모두 원문 그대로 처리.

#### 필수 오류 검출
- 미정의 라벨/심볼, 중복 라벨, `.equ` 재정의 및 라벨과의 이름 충돌, 지시어 예약어(`.text:`, `.word:` 등)의 라벨 사용
- 즉시값 범위 초과: I/S 12비트(`-2048..2047`), shift `shamt`(`0..31`), CSR `uimm5`(`0..31`), U-type 20비트(`-0x80000..0xFFFFF`), `li`/`.word` 32비트 범위, `.byte`(`-128..255`), `.half`(`-32768..65535`), `.space`/`.align` 범위
- 분기(`-4096..4094`)·점프(`-1048576..1048574`) 범위 초과 및 **홀수 오프셋**
- 잘못된 레지스터(`x32`, `r0` 등), 잘못된 피연산자 개수/종류, 빈 피연산자·괄호/따옴표 미종료, 0 나눗셈·시프트 범위 오류
- 미지원 명령어(F/D/A/C 확장 등: `fadd.s`, `lr.w`, `c.addi`) 및 미지원 지시어(`.section`, `.rodata`, `.float`, `.set` 등)
- `.bss` 섹션 내 값 기록 지시어(`.byte`/`.half`/`.word`/`.ascii`/`.asciz`), 명령어, 0이 아닌 `.space` fill

---

## 5. AI 활용 내역 및 초기 생성·검증 프롬프트

### 5.1 AI 개발 워크플로우 요약
1. **규격 확정 및 계약 설계**: 과제 PDF와 `examples/asm_example1~4/*.cpulator.bin` 역어셈블 결과를 대조하여 [`PROJECT_BRIEF.md`](./PROJECT_BRIEF.md)와 공용 계약 헤더([`include/rv32asm_*.h`](./include/rv32asm_types.h))를 먼저 확정했습니다.
2. **모듈 분해 및 구현**: 당초 Frontend(Claude Code) / Backend(Codex) 병렬 분업을 시도했으나 외부 CLI 할당량 소진(`402`)으로 인해 독립 Antigravity 구현 에이전트로 전환하여 Frontend·Backend·CLI·테스트 전 모듈을 일괄 구현했습니다.
3. **서브 에이전트 감사(QA) 및 재검증**: 구현 완료 후 독립 감사 에이전트들이 Frontend/Backend/계약을 교차 감사하여 경계 결함 2건(오류 시 기존 `.bin` 잔존, 지시어 예약어 라벨 허용)과 테스트 갭을 식별·수정하고, `clangd` 포매팅 및 전체 재검증을 마쳤습니다.

### 5.2 초기 생성 및 검증 프롬프트 (실제 사용 원문 요약·발췌)

<details>
<summary><strong>1) 독립 구현·검증 워커 초기 프롬프트 (전문)</strong></summary>

```text
당신은 rv32asm에서 실행되는 독립 백그라운드 RV32IM 어셈블러 구현·검증 에이전트입니다.
반드시 전역 지침(한국어 작성, 코드 수정/명령 실행 전 3~5줄 이상 의도·부작용 설명, 오류 시 원인 가설 수립, 범위 준수)과 PROJECT_BRIEF.md를 100% 준수하여 처음부터 끝까지 완주하세요.

### 작업 목표 및 완료 기준
1. 먼저 PROJECT_BRIEF.md, include/rv32asm_types.h, include/rv32asm_frontend.h, include/rv32asm_backend.h, CMakeLists.txt, examples/asm_example1~4/*.s를 읽으세요.
2. include/rv32asm_*.h 계약을 따르는 완전한 C23 RV32I+M+Zicsr 어셈블러 구현:
   - Frontend: src/symtab.c, src/expr.c, src/lexer.c, src/parser.c
   - Backend & CLI: src/encoder.c, src/layout.c, src/assembler.c, src/main.c
   - PROJECT_BRIEF.md 2.2절의 CPUlator rv32-de10-lite 실측 호환 규칙을 100% 준수:
     - TEXT_START = 0x00000000, 미리 정의 심볼 5종(TEXT_START, _data_start, _bss_start, _bss_end, _stack_top=0x00040000).
     - .data는 .text 직후 추가 16바이트 패딩 없이 즉시 시작 (.align k 지시어만 2^k 바이트 0 패딩 적용).
     - li rd, imm: -2048..2047 -> addi rd, x0, imm; 그 외 lo == 0 -> 단일 lui rd, hi (4B); lo != 0 -> lui rd, hi + addi rd, rd, lo (8B).
     - la rd, symbol: 고정점 반복 레이아웃 수행. 대상이 .data(또는 .bss) 라벨이고 주소가 -2048..2047이면 1명령 addi rd, x0, addr (4B)로 릴랙스; 그 외(.text 라벨 HANDLER 포함, 또는 주소 >= 2048)는 auipc rd, hi + addi rd, rd, lo (8B).
     - jal label (1-op) -> jal ra, label (rd=x1).
     - 56개 CPU 명령어 + 모든 가상 명령어 + 11개 지시어 + 정수 상수 수식 + 모든 오류 검출.
   - CLI: ./build/program <prog.s> 실행 시 현재 작업 디렉터리(getcwd)에 <basename_without_ext>.bin 생성. 오류 시 .bin 절대 미생성, stderr에 오류 출력, exit(1).
3. 단위 테스트 및 CPUlator 통합 테스트 작성 (tests/test_frontend.c, tests/test_backend.c, tests/test_e2e.c).
4. devcontainer에서 CMake+Ninja 빌드, ctest 실행, 임시 디렉터리에서 examples/asm_example1~4/*.s 4종 어셈블 후 *.cpulator.bin과 바이트 단위 비교, 오류 입력 테스트로 비정상 종료 및 .bin 미생성 확인.
5. clangd 포매팅 수행, clang-format --dry-run --Werror 통과 후 재빌드·ctest·4종 바이너리 비교 재확인.
6. 임시 검증 파일 삭제, 구현된 소스·테스트 파일만 main 브랜치에 커밋.
```

</details>

<details>
<summary><strong>2) 초기 모듈 분업용 Frontend / Backend 상세 설계 프롬프트 (핵심 발췌)</strong></summary>

- **Frontend 프롬프트 핵심 지시**:
  - `src/symtab.c`: `rv32_program_{init,free,set_error}`, `rv32_symtab_{init,free,find,upsert,init_predefined}` 구현.
  - `src/expr.c`: 10진/`0x`/`0b`/문자 리터럴/심볼/괄호/단항 `+ - ~`/이항 `* / % + - << >> & ^ |` C 우선순위 평가기, 예제 실제 수식 `(1 << IRQ_TIMER) | (1 << IRQ_KEY)`, `0x80000000 | IRQ_TIMER`, `SCREEN_H * 512 / 4`, `-'0'`, `-'a' + 10` 필수 통과.
  - `src/lexer.c` & `src/parser.c`: 문자열·문자 리터럴 내부 `#`/`,` 보호, `imm(rs1)` vs 괄호 수식 구분, 레지스터 32개 + ABI + 9종 CSR + 11종 지시어 + 미지원 지시어/중복 라벨/재정의/`.bss` 위반 검출.
- **Backend & CLI 프롬프트 핵심 지시**:
  - `src/encoder.c`: R/I/S/B/U/J 6종 포맷 인코더, 56개 CPU 명령어 + 전체 가상 명령어(`li` 단일 `lui` 최적화, `la` 릴랙스/비릴랙스, `jal label`→`ra`), 모든 즉시값·분기·점프 범위 및 짝수 정렬 검사.
  - `src/layout.c`: 고정점 반복 루프로 `.text`→`.data`(추가 패딩 없음)→`.bss` 배치 및 `.data`/`.bss` `< 2048` 대상 `la` 릴랙세이션 수렴.
  - `src/assembler.c` & `src/main.c`: 리틀엔디언 `.text || .data` 출력(`.bss` 제외), 오류 시 `.bin` 미생성, 현재 작업 디렉터리에 `<basename_without_ext>.bin` 생성.

</details>

<details>
<summary><strong>3) 검증 및 QA 감사 프롬프트 핵심 항목</strong></summary>

- **ISA & CPUlator 호환 감사**: 56개 명령어 opcode/funct3/funct7 전수 대조, `li`/`la`/`jal` 실측 규칙 준수 여부, 즉시값·분기·점프 경계 및 홀수 오프셋 검출 점검.
- **Frontend & 수식 감사**: 연산자 우선순위, 이스케이프 시퀀스(`\b`, `\r`, `\n`, `\xHH`), 메모리 오퍼랜드와 괄호 수식의 모호성, 11종 지시어·`.bss` 규칙·예약어 충돌 점검.
- **동적·정적 검증**: `cc -std=gnu2x -Wall -Wextra -Wshadow -Werror -fsanitize=address,undefined` 교차 실행, CLI 오류 입력 12종(`exit(1)`, `stderr` 출력, `.bin` 미생성/잔존 제거), `clangd` LSP 포매팅 및 `clang-format --dry-run --Werror` 통과 검증.

</details>

---

## 6. 개발·검증 과정 및 발생 에러·수정 이력 (과정 문서)

### 6.1 커밋 타임라인
| 커밋 | 내용 |
| --- | --- |
| `91151df` | 초기 프로젝트 셋업 (`CMakeLists.txt`, Dev Container, `.clang-format`, 예제 4종 및 기준 바이너리) |
| `2d284f4` | 설계 기준서(`PROJECT_BRIEF.md`), 공용 계약 헤더(`include/rv32asm_*.h`), 모듈 스텁 부트스트랩 |
| `85c6f14` | Frontend/Backend/CLI 전체 구현, 단위·E2E 테스트 작성, CPUlator 4종 검증 및 `clangd` 포매팅 적용 |
| `11676e4` | QA 감사 결함 2건 수정(오류 시 기존 `.bin` 제거, 지시어 예약어 라벨 차단) 및 경계 테스트 보강 |
| `9d5c2ac` | `examples/asm_example2/asm_example2.cpulator.bin` 끝 4바이트 정렬 워드 포함(736B → 740B) 보정 |

### 6.2 검증 과정에서 발생한 에러·이슈 및 수정 내역

#### ① 과제 PDF 명세와 CPUlator(`rv32-de10-lite`) 실측 기준 바이너리 간 불일치
- **발견 과정**: `examples/asm_example1~4/*.cpulator.bin`을 역어셈블해 과제 PDF 슬라이드와 대조하는 초기 분석 단계에서 5가지 차이점을 발견했습니다.
  1. `TEXT_START`: PDF 3쪽은 `0x00010000` + 섹션 간 16B 패딩을 기술했으나, 실제 CPUlator 덤프는 `0x00000000` 시작 및 `.text` 직후 추가 패딩 없이 `.data` 배치.
  2. `li rd, imm`: PDF 12쪽은 `lo == 0`이어도 `lui + addi` 2명령으로 기술했으나, CPUlator는 `lo == 0`이면 단일 `lui rd, hi` (4B)만 생성.
  3. `la rd, symbol`: PDF 12쪽은 항상 `auipc + addi` (8B)로 기술했으나, CPUlator(GNU `ld --relax`)는 `.data`/`.bss` 라벨 주소가 `-2048..2047`일 때 1명령 `addi rd, x0, addr` (4B)로 릴랙스(단 `.text` 라벨 `HANDLER`나 주소 `>= 2048`은 8B 유지).
  4. `jal label` (1-op): PDF 11쪽 표에는 `jal a0, label`로 오기되어 있었으나, CPUlator 바이너리 전수 확인 결과 표준 RISC-V 규격인 `jal ra, label` (`rd = x1`).
  5. 예제 원문 문법: PDF 13쪽에서 생략 가능으로 분류한 정수 수식(`(1 << IRQ_TIMER) | (1 << IRQ_KEY)`, `0x80000000 | IRQ_TIMER`, `SCREEN_H * 512 / 4`, `-'0'`, `-'a' + 10`)과 추가 가상 명령어(`bgtz`, `bltz`, `csrs`), 이스케이프(`\r`, `\b`)가 실제 예제 1~4에 포함됨.
- **수정 및 해결**: 실측 규칙을 [`PROJECT_BRIEF.md`](./PROJECT_BRIEF.md) 2.2절의 SSOT로 확정하고, 고정점 반복 `la` 릴랙세이션(`src/layout.c`), `li` `lo == 0` 단일 `lui` 최적화(`src/encoder.c`), C 우선순위 64비트 수식 평가기(`src/expr.c`)를 구현하여 4종 예제를 수정 없이 100% 바이트 일치시켰습니다.

#### ② GCC 13.3 환경에서 `-std=gnu23` 직접 호출 시 컴파일 에러
- **발생 에러**: 정적 경고 및 ASan/UBSan 교차 검증을 위해 devcontainer 내부 `cc`를 직접 호출했을 때 `cc: error: unrecognized command-line option '-std=gnu23'; did you mean '-std=gnu2x'?` 오류 발생.
- **원인 가설**: devcontainer의 GCC 13.3.0은 C23 표준 플래그로 `-std=gnu23` 대신 `-std=gnu2x`를 사용합니다(CMake 3.28은 `CMAKE_C_STANDARD 23`을 GCC 13에서 자동으로 `-std=gnu2x`로 매핑함).
- **수정 및 검증**: `-std=gnu2x -Wall -Wextra -Wshadow -Werror -fsanitize=address,undefined`로 전 테스트 스위트(`test_frontend`, `test_backend`, `test_e2e`)와 `program` CLI(`asm_example4.s`)를 재컴파일·실행하여 경고 0건, 메모리 누수·UB 0건을 확인했습니다.

#### ③ 어셈블 오류 시 기존 동명 `.bin` 파일 잔존 결함 (QA 감사 — Major)
- **발견 내용**: 초기 구현(`85c6f14`)은 어셈블 실패 시 출력 파일을 열지 않아 신규 `.bin`을 생성하지는 않았으나, 작업 디렉터리에 **이미 이전 성공 실행의 동명 `.bin` 파일이 존재하던 경우** 오류 발생 후에도 구버전 `.bin`이 그대로 남는 문제가 있었습니다.
- **수정 내용** (커밋 `11676e4`): [`src/assembler.c`](./src/assembler.c)에 `remove_stale_output_bin()` 헬퍼를 추가하여 모든 오류 반환 경로에서 기존 출력 `.bin`을 삭제하도록 수정했습니다(단, `input_path`와 `output_bin_path`가 동일한 경로인 경우 입력 소스 훼손을 막기 위해 삭제를 건너뜁니다). [`tests/test_e2e.c`](./tests/test_e2e.c)에 기존 더미 `.bin` 존재 상태에서 오류 어셈블 시 파일이 완전 제거되는 회귀 테스트를 추가해 검증했습니다.

#### ④ 지시어 예약어 이름의 라벨 정의 허용 결함 (QA 감사 — Minor)
- **발견 내용**: 라벨 식별자가 `.`으로 시작할 수 있어(`.L0:` 등 로컬 라벨 지원), 초기 파서에서는 `.text:`, `.word:`처럼 지시어 예약어와 동일한 이름도 라벨로 등록되는 경계 결함이 있었습니다.
- **수정 내용** (커밋 `11676e4`): [`src/parser.c`](./src/parser.c)에 `is_reserved_directive_name()`을 추가하여 13종 지시어 예약어(`.text`, `.data`, `.bss`, `.globl`, `.global`, `.equ`, `.byte`, `.half`, `.word`, `.ascii`, `.asciz`, `.space`, `.align`)를 라벨로 정의할 때 명시적 파싱 오류를 반환하도록 수정하고(일반 `.L0:` 라벨은 정상 유지), [`tests/test_frontend.c`](./tests/test_frontend.c)에 회귀 테스트를 추가했습니다.

#### ⑤ `asm_example2.cpulator.bin` 끝 4바이트 정렬 워드 보정 (커밋 `9d5c2ac` 및 `test_e2e.c` 정합성 갱신)
- **발견 내용**: `examples/asm_example2/asm_example2.s`는 마지막 줄의 `STR_FAIL: .asciz "FAIL: too early!\n"` 뒤에 `.align 2`가 있어 정상 어셈블 시 740바이트(끝 4바이트 `00 00 00 00`)가 생성됩니다. 초기 기준 덤프 파일은 끝 all-zero 1워드가 잘린 736바이트였으나, `9d5c2ac` 커밋에서 740바이트 전체 덤프로 보정되었습니다.
- **수정 내용**: 보정된 740바이트 기준 파일에 맞춰 [`tests/test_e2e.c`](./tests/test_e2e.c)의 기존 736B 예외 분기(`allow_trailing_zero_word`)를 제거하고, 예제 1~4 전부를 동일한 100% 바이트 일치 검증으로 일원화하여 `ctest` 3/3 전체 통과를 확인했습니다.

#### ⑥ `clangd` LSP 포매팅 및 헤더 스타일 통일
- **진행 내용**: `.clang-format` 규격(Google 스타일 기반, 4칸 들여쓰기, `BreakBeforeBraces: Custom`)을 전 파일에 적용하기 위해 `clangd` LSP 포매팅을 수행했고, 포인터 정렬(`char*`) 및 주석 간격이 통일되어 `clang-format --dry-run --Werror include/*.h src/*.c src/*.h tests/*.c`를 위반 0건으로 통과한 뒤 전체 재빌드·재검증을 마쳤습니다.

---

## 7. 최종 검증 결과 (결과 문서)

### 7.1 빌드 · 단위 테스트 · 정적/동적 분석 결과
| 항목 | 실행 명령 / 조건 | 결과 |
| --- | --- | --- |
| **CMake + Ninja 빌드** | `cmake -B build -S . -G Ninja && cmake --build build -j$(nproc)` | **PASS** (경고 0, 오류 0) |
| **프론트엔드 단위 테스트** | `test_frontend` (심볼 테이블, 레지스터/CSR, 수식, 지시어, 경계·오류 케이스) | **PASS** |
| **백엔드 단위 테스트** | `test_backend` (6종 인코더, 56개 CPU 명령어, 가상 명령어, `li`/`la` 릴랙세이션, 오류 케이스) | **PASS** |
| **E2E 통합 테스트** | `test_e2e` (CPUlator 예제 4종 100% 바이트 비교 및 오류 시 `.bin` 미생성/잔존 제거) | **PASS** (`ctest` 3/3 100%) |
| **엄격 경고 + Sanitizer** | `cc -std=gnu2x -Wall -Wextra -Wshadow -Werror -fsanitize=address,undefined` | **PASS** (경고 0, 누수 0, UB 0) |
| **코드 포매팅 검증** | `clang-format --dry-run --Werror include/*.h src/*.c src/*.h tests/*.c` | **PASS** (위반 0건) |

### 7.2 CPUlator (`rv32-de10-lite`) 4종 예제 바이트 단위 비교 결과
`./build/program`으로 4종 예제를 어셈블한 결과와 기준 바이너리(`examples/asm_example1~4/*.cpulator.bin`, 최신 커밋 `9d5c2ac` 기준)를 `cmp -s`로 전수 비교한 결과입니다.

| 예제 | 소스 파일 | 생성 크기 | 기준 크기 | 바이트 단위 비교 결과 |
| --- | --- | ---: | ---: | --- |
| 예제 1 (스톱워치) | `examples/asm_example1/asm_example1.s` | 632 B | 632 B | **100% 일치** (차이 0 B) |
| 예제 2 (반응 속도 측정기) | `examples/asm_example2/asm_example2.s` | 740 B | 740 B | **100% 일치** (차이 0 B) |
| 예제 3 (공 튀기기) | `examples/asm_example3/asm_example3.s` | 808 B | 808 B | **100% 일치** (차이 0 B) |
| 예제 4 (간단한 명령 해석기) | `examples/asm_example4/asm_example4.s` | 2268 B | 2268 B | **100% 일치** (차이 0 B) |

### 7.3 CLI 오류 입력 검증 결과 (12종)
모든 오류 입력에 대해 비정상 종료(`exit(1)`), 줄 번호·원인이 포함된 `stderr` 진단 메시지 출력, 그리고 `.bin` 파일 미생성을 확인했습니다.

| 분류 | 테스트 입력 예시 | 종료 코드 | `.bin` 생성 여부 |
| --- | --- | :---: | :---: |
| 미정의 라벨 | `j NO_SUCH_LABEL` | `1` | 미생성 |
| 중복 라벨 | `L1: nop` / `L1: nop` | `1` | 미생성 |
| `.equ` 재정의 | `.equ X, 1` / `.equ X, 2` | `1` | 미생성 |
| 12비트 즉시값 초과 | `addi x1, x2, 4096` | `1` | 미생성 |
| 분기 범위 초과 | `beq x1, x2, FAR` (`> 4094`) | `1` | 미생성 |
| 홀수 분기 오프셋 | `beq x1, x2, ODD` (`.byte 1` 후 라벨) | `1` | 미생성 |
| 잘못된 레지스터 | `add x32, x1, x2` | `1` | 미생성 |
| 미지원 명령어 (F 확장) | `fadd.s f0, f1, f2` | `1` | 미생성 |
| 미지원 지시어 | `.unknown_dir 1` | `1` | 미생성 |
| `.bss` 내 값 지시어 | `.bss` + `.word 123` | `1` | 미생성 |
| 존재하지 않는 입력 파일 | `./build/program does_not_exist.s` | `1` | 미생성 |
| 잘못된 CLI 인자 개수 | `./build/program` | `1` | 미생성 |
