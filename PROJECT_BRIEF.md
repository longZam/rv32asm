# Project Brief (SSOT) — RV32IM Assembler (`rv32asm`)

> 이 문서는 오케스트레이터(`agy`), Claude Code(경로 A), Codex가 공유하는 **본래 목적 및 범위 기준서(Single Source of Truth)**입니다.

## 1. 본래 목적 (Core Goal)
- C23(CMake + Ninja)으로 **RV32I + M + Zicsr 어셈블러**(`./build/program`)를 구현하여, **CPUlator `rv32-de10-lite` 머신용 어셈블러와 바이트 단위로 동일한 raw binary 출력**을 생성한다.
- 실행 시나리오: `./build/program <prog.s>` 실행 시 정상 어셈블되면 현재 터미널 작업 디렉터리(`getcwd`)에 `<filename_without_file_extension>.bin` 파일을 생성하며, 오류가 하나라도 있으면 0이 아닌 종료 코드와 함께 오류 메시지를 `stderr`에 출력하고 `.bin` 파일을 생성하지 않는다.

## 2. 요구사항 범위 (In Scope)

### 2.1 CLI 및 출력 규칙
- [ ] `./build/program <prog.s>` (입력 경로의 basename에서 마지막 확장자만 제거한 `<name>.bin`을 현재 작업 디렉터리에 생성).
- [ ] 오류 발생 시 어떤 `.bin` 파일도 생성(또는 잔존)하지 않고, 줄 번호와 사유를 `stderr`에 출력하며 `exit(1)` 반환.
- [ ] `examples/asm_example1~4/asm_example*.s` 어셈블 결과를 대응하는 `*.cpulator.bin`과 바이트 단위 검증.

### 2.2 CPUlator (`rv32-de10-lite`) 실측 바이너리 호환 규칙 (최우선 기준)
`examples/asm_example1~4/*.cpulator.bin` 역어셈블로 확정된 정확 규칙:
1. **기본 로드 주소 (`TEXT_START`)**: `0x00000000`.
   - 미리 정의된 심볼 5종은 모두 지원한다: `TEXT_START` (`0x00000000`), `_data_start`, `_bss_start`, `_bss_end`, `_stack_top` (`0x00040000`).
2. **섹션 배치**:
   - `.text`, `.data`, `.bss`가 여러 번 등장해도 각 영역에 순서대로 이어 붙인다. 파일 첫 줄에 섹션 지시어가 없으면 `.text`로 간주한다.
   - `.data`는 `.text` 끝 직후에 **추가 16바이트 패딩 없이 연속 배치**된다 (`.data` 내부의 `.align k` 지시어만 `2^k` 바이트 0 패딩을 적용).
   - `.bss`는 크기만 계산하며 `.bin` 파일에는 기록하지 않는다 (`.bss` 안에서 `.space`/`.align`/라벨 외 값을 기록하는 지시어 `.byte`/`.half`/`.word`/`.ascii`/`.asciz`나 명령어가 오면 오류).
3. **`li rd, imm` 확장 규칙 (CPUlator 동일)**:
   - `-2048 <= imm <= 2047`: `addi rd, x0, imm` (1명령, 4바이트)
   - 그 외: `hi = ((uint32_t)((int32_t)imm + 0x800)) >> 12`, `lo = (int32_t)imm - (int32_t)(hi << 12)` (범위 `-2048..2047`)
     - **`lo == 0`이면 `lui rd, hi` 1명령(4바이트)만 생성** (예: `0x04000000`, `0xFF202000`, `0x50000`, `0x8000`).
     - **`lo != 0`이면 `lui rd, hi` + `addi rd, rd, lo` 2명령(8바이트) 생성**.
4. **`la rd, symbol` 확장 및 릴랙세이션 규칙 (CPUlator GNU ld 동일)**:
   - **고정점(fixed-point) 반복 레이아웃**으로 수렴할 때까지 주소를 계산한다.
   - 대상 `symbol`이 **`.data`(또는 `.bss`) 섹션 라벨이고 최종 주소가 `-2048 <= addr <= 2047` (`0x000..0x7FF`)**이면:
     - 1명령(4바이트) **`addi rd, x0, addr`**로 릴랙스한다.
   - 그 외(대상 `symbol`이 **`.text` 섹션 라벨**(예: `HANDLER`)이거나 주소가 `>= 2048`인 `.data` 라벨):
     - 2명령(8바이트) **`auipc rd, hi` + `addi rd, rd, lo`** (`delta = addr(symbol) - PC(auipc)`, `hi = ((uint32_t)(delta + 0x800)) >> 12`, `lo = delta - (hi << 12)`).
5. **`jal` 1-피연산자 가상 명령**:
   - `jal label`은 **`jal ra, label`** (`rd = x1`)로 인코딩한다 (`asm_example1~4.cpulator.bin` 전수 확인 완료; PDF 표의 `a0`는 오타임).
6. **예제 2 끝 4바이트 참고**:
   - `asm_example2.s`의 `.data` 끝(`STR_FAIL: .asciz "FAIL: too early!\n"` + `.align 2`)은 정상 인코딩 시 740바이트(끝 4바이트 `00 00 00 00`)이며, `asm_example2.cpulator.bin`(736바이트)은 끝의 all-zero 1워드만 제외된 덤프이다. `example1`(632B), `example3`(808B), `example4`(2268B)은 전체 길이·바이트 100% 일치, `example2`는 `0..735` 바이트 100% 일치 + 잔여 4바이트 `00 00 00 00` 확인으로 검증한다.

### 2.3 지원 명령어 · 가상 명령어 · 지시어 · 문법
- **CPU 명령 56개 (RV32I 40 + M 8 + Zicsr/특권 8)**:
  - R-type (18): `add`, `sub`, `sll`, `slt`, `sltu`, `xor`, `srl`, `sra`, `or`, `and`, `mul`, `mulh`, `mulhsu`, `mulhu`, `div`, `divu`, `rem`, `remu`
  - I-type (15): `addi`, `slti`, `sltiu`, `xori`, `ori`, `andi`, `slli`, `srli`, `srai`, `lb`, `lh`, `lw`, `lbu`, `lhu`, `jalr` (또한 `jalr rd, rs1, imm` / `jalr rs1` 폼도 지원, 메모리 `imm(rs1)`에서 `imm` 생략 시 `0`)
  - S-type (3): `sb`, `sh`, `sw`
  - B-type (6): `beq`, `bne`, `blt`, `bge`, `bltu`, `bgeu`
  - U/J/System (6): `lui`, `auipc`, `jal`, `ecall` (`0x00000073`), `ebreak` (`0x00100073`), `fence` (`0x0FF0000F`, 인자 없음)
  - CSR/Privileged (8): `csrrw`, `csrrs`, `csrrc`, `csrrwi`, `csrrsi`, `csrrci`, `mret` (`0x30200073`), `wfi` (`0x10500073`)
  - CSR 이름 9종 + 숫자(`0x000..0xFFF`): `mstatus`(0x300), `mie`(0x304), `mtvec`(0x305), `mscratch`(0x340), `mepc`(0x341), `mcause`(0x342), `mtval`(0x343), `mip`(0x344), `mhartid`(0xF14)
- **가상 명령어 (PDF 20개 + 예제 사용 표준 RISC-V 가상 명령)**:
  - `li`, `la`, `mv`, `nop`, `not`, `neg`, `j`, `jr`, `jal label` (`jal ra, label`), `call` (`jal ra, label`), `ret` (`jalr x0, 0(ra)`)
  - 분기: `beqz`, `bnez`, `blez` (`bge x0, rs, L`), `bgez` (`bge rs, x0, L`), `bltz` (`blt rs, x0, L`), `bgtz` (`blt x0, rs, L`), `bgt`, `ble`, `bgtu`, `bleu`
  - 비교: `seqz` (`sltiu rd, rs, 1`), `snez` (`sltu rd, x0, rs`), `sltz` (`slt rd, rs, x0`), `sgtz` (`slt rd, x0, rs`)
  - CSR: `csrr rd, csr`, `csrw csr, rs`, `csrs csr, rs` (`csrrs x0, csr, rs`), `csrc csr, rs` (`csrrc x0, csr, rs`), `csrsi csr, uimm5`, `csrci csr, uimm5`, `csrwi csr, uimm5`
- **지시어 11개**:
  - `.text`, `.data`, `.bss`, `.globl`/`.global`, `.equ` (재정의 불가), `.byte` (-128..255), `.half` (-32768..65535), `.word` (32비트 정수/라벨/.equ), `.ascii`, `.asciz` (`\n`, `\t`, `\r`, `\b`, `\0`, `\\`, `\"`, `\'`), `.space`, `.align` (`2^k` 바이트 0 패딩)
- **문법 및 상수 수식**:
  - 주석 `#`~줄 끝, 라벨(`[A-Za-z_.][A-Za-z0-9_.]*:`), 10진/0x 16진/0b 2진/음수/문자 상수(`'A'`, `'\r'`, `'\n'`, `'\0'`, `'\\'`, `'\''`), 레지스터 `x0~x31` 및 ABI 이름(`zero`, `ra`, `sp`, `gp`, `tp`, `t0~t6`, `s0~s11`, `a0~a7`, `fp`=`s0`).
  - 정수 상수 수식 지원 필수 (`examples/`에서 사용): `(1 << IRQ_TIMER) | (1 << IRQ_KEY)`, `0x80000000 | IRQ_TIMER`, `SCREEN_H * 512 / 4`, `-'0'`, `-'a' + 10` 등 C 우선순위 기반 `+ - * / % << >> & ^ | ~` 및 괄호, 단항 `+ - ~`.
- **필수 오류 검출**:
  - 미정의 라벨/심볼, 중복 라벨, `.equ` 재정의, 즉시값 범위 초과 (I/S 12비트 `-2048..2047`, shamt `0..31`, uimm5 `0..31`, U-type `0..0xFFFFF` 또는 signed 20bit, `.byte`/`.half`), 분기(`±4 KiB`)·점프(`±1 MiB`) 범위 초과 및 홀수 오프셋, 잘못된 레지스터·피연산자 개수, 알 수 없는 명령어/지시어(F/D/A/C/미지원 지시어 등), `.bss` 내 값 지시어.

## 3. 금지 및 범위 외 사항 (Out of Scope / Guardrails)
- `CMakeLists.txt`, `.clang-format`, `.clangd`, `examples/` 원본 파일, `include/rv32asm_*.h` 공용 계약 헤더는 오케스트레이터 승인 없이 임의 수정 금지.
- 지정된 소유 파일 외 상대 에이전트 담당 파일 수정 금지.
- F/D/A/C 확장, ELF/HEX 출력, 링커, 과제 제출/영상 녹화는 범위 외.
- 빌드·테스트·포매팅은 반드시 실행 중인 devcontainer(`docker exec -u vscode f5dd57d6d638 ...`, 컨테이너 내부 루트 `/workspaces/rv32asm`)를 사용한다.
- 모든 작성/수정 C 소스 및 헤더는 `.clang-format` 규칙을 따르며 `clangd` 언어 서버(또는 `.orch/format_clangd.py`)로 포매팅한다.

## 4. 에이전트 역할 및 파일 소유권 (Ownership)
- **Orchestrator (`agy`)**: 공용 계약 정의, 5분 주기 의도 감시·범위 이탈 교정, 최종 브랜치 병합, 통합 빌드/검증/포매팅.
- **Claude Code (경로 A, 워크트리 `.claude/worktrees/rv32asm-claude`)**:
  - 소유 파일: `src/lexer.c`, `src/expr.c`, `src/parser.c`, `src/symtab.c`, `tests/test_frontend.c` (필요 시 내부 전용 헤더 `src/frontend_internal.h` 추가 가능)
  - 역할: 어셈블리 렉서·상수 수식 평가기·지시어/명령어/피연산자 파서·심볼 테이블 구현 및 프론트엔드 단위 테스트 작성/검증.
- **Codex (워크트리 `.worktrees/codex`, 브랜치 `codex/backend`)**:
  - 소유 파일: `src/encoder.c`, `src/layout.c`, `src/assembler.c`, `src/main.c`, `tests/test_backend.c` (필요 시 내부 전용 헤더 `src/backend_internal.h` 추가 가능)
  - 역할: RV32I+M+Zicsr 56명령 및 가상 명령어 인코더, 고정점 `la` 릴랙세이션 포함 Pass1/Pass2 섹션 레이아웃, raw binary 생성기, CLI `src/main.c`, 백엔드 단위 테스트 작성/검증.

## 5. 완료 기준 (Definition of Done)
- [ ] devcontainer(`f5dd57d6d638`)에서 `cmake -B build -S . -G Ninja && cmake --build build -j$(nproc)` 경고/오류 없이 빌드 성공.
- [ ] `ctest --test-dir build --output-on-failure` 전체 테스트 100% 통과.
- [ ] `./build/program examples/asm_example{1..4}/asm_example{1..4}.s` 실행 시 현재 작업 디렉터리에 `asm_example{1..4}.bin` 생성 및 CPUlator 기준 바이너리 검증 100% 통과.
- [ ] 오류 입력(미정의 라벨, 중복 라벨, 즉시값 초과, 분기 범위 초과, 잘못된 레지스터, 미지원 명령어 등)에 대해 0이 아닌 종료 코드 반환 및 `.bin` 미생성 검증 통과.
- [ ] 모든 `.c`/`.h` 파일이 `clangd` LSP 포매팅 및 `clang-format --dry-run --Werror` 통과.
