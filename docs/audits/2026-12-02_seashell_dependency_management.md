# Palea 의존성 관리 점검

2026-12-02 점검. 채택된 표면은 [패키지 계약](../stdlib/109_package_module_resolver_contract.md)이 소유한다. 아래 도입 순서는 V1 이후 제안이다.

## 현재 무엇을 고정하는가

| 경계 | 현재 책임자와 동작 | 남은 경계 |
| --- | --- | --- |
| 소스 모듈 | `import`는 가져오는 파일 기준의 상대 경로를 해석한다. `namespace`와 `export`가 공개 이름을 정하고 `use`는 컴파일러가 아는 표준 라이브러리를 선택한다. | 파일 해석에는 패키지 버전이나 원격 저장소 해석이 없다. |
| 프로젝트 의존성 | Palea가 `pgy.toml`을 읽고 로컬 앱·테스트 진입점과 백엔드를 정한다. `pgy.lock`이 있으면 현재 manifest와 대조한다. | lock은 `path:.` 행 하나를 기록한다. 테스트 진입점, 전이 그래프, 소스 해시, 정확한 컴파일러와 런타임 ABI는 고정하지 않는다. 비어 있지 않은 의존성 선언과 `install`·`publish`는 거부된다. |
| 컴파일러 빌드 | Makefile과 CI가 C 컴파일러와 LLVM을 공급한다. `llvm-config`와 시스템 라이브러리를 탐색하며 동봉된 LLVM 헤더는 호환용이다. Linux CI는 러너와 apt가 제공하는 버전을 설치한다. | 출시 산출물을 재현하려면 실제 선택된 컴파일러, LLVM 헤더·라이브러리, OS 이미지와 아키텍처를 고정해야 한다. |
| 증명과 편집기 | Rocq CI는 기본 이미지 digest와 Rocq 9.3.0·Stdlib 9.2.0을 고정한다. 두 VS Code 확장은 각각 npm lock을 유지한다. | Rocq 설치 시 opam 색인을 갱신하므로 전이 패키지 해석까지 고정하지는 않는다. |

구현 근거는 [manifest 파서](../../src/compiler/pkg_manifest.c), [lock 생성·검증](../../src/compiler/pkg_lock.c), [패키지 명령](../../src/compiler/pkg.c), [빌드 설정](../../Makefile), [CI](../../.github/workflows/ci.yml), [Rocq 설치](../../scripts/install_rocq_toolchain.sh)에 있다.

`new`가 따로 생성하던 manifest와 lock을 제거했다. `init`·`new`·`package`는 검증한 manifest에서 같은 lock을 생성한다. 초기화에서 기존 lock을 발견하면 거부하고 그대로 보존한다. `package`의 명시적 갱신은 기존 파일에 직접 쓴다. 쓰기 실패를 보고하지만 중간 실패 때 이전 lock을 보존하는 원자적 발행은 다음 스키마에서 다뤄야 한다. [패키지 동작 검사](../../tests/language/package_module_resolver_smoke.sh)

## 도입 순서 제안

1. **출시 빌드 환경부터 고정한다.** OS·아키텍처별 출시 환경에서 C 컴파일러와 LLVM 헤더·라이브러리를 함께 선택하고, 이미지 digest나 패키지 스냅샷과 실제 선택값을 빌드 기록에 남긴다. 개발 환경의 호환 범위는 유지할 수 있다. 사용자 프로젝트 lock과 컴파일러를 만드는 도구의 고정 기록은 각자의 입력에서 관리한다.
2. **V1 이후 로컬 패키지부터 연다.** `pgy.toml`은 직접 의존성을 선언하고 Palea의 명시적 해석 명령은 승인한 소스·패키지 이름·정확한 버전과 전이 간선을 lock에 발행한다. 실제 두 프로젝트를 연결해 공통 의존성이 같은 노드로 해석되는지, 순환·버전 충돌·오래되거나 없는 lock이 거부되는지 검증한다. 잠긴 빌드는 그 그래프를 오프라인으로 소비하며 갱신이 필요하면 사용자에게 알린다. [Cargo manifest와 lock](https://doc.rust-lang.org/cargo/guide/cargo-toml-vs-cargo-lock.html) · [Cargo 오프라인 빌드와 vendor](https://doc.rust-lang.org/stable/cargo/commands/cargo-vendor.html)
3. **고정된 원격 소스와 배포를 순서대로 연다.** 먼저 Git의 정확한 커밋이나 아카이브 digest, 가져온 소스의 해시 검증과 원자적 lock 발행을 붙인다. 실제 버전 충돌 사례를 바탕으로 버전 해석을 설계한 뒤 레지스트리의 배포·게시자 신뢰를 다룬다. 잠긴 패키지가 선언한 효과와 권한은 기존 AIR/MIR 검증기가 승인해야 한다. 물리적 컴파일·링크 묶음은 승인된 그래프에서 `BuildUnit`으로 투영한다. [Go 모듈 무결성 검사](https://go.dev/ref/mod#authenticating) · [Pergyra 모듈 설계 7절](../language/202_module_authority_boundary_design.md)

## V1 이후 의존성 트리 제안

`pgy package`가 승인한 의존성 그래프를 `pgy.lock`에 기록하고, `pgy tree`는 그 그래프를 현재 패키지에서 펼쳐 보여준다. 패키지는 해석된 소스·이름·정확한 버전으로 식별한다. 같은 패키지에 이르는 간선은 각각 표시하고, 하위 트리는 처음 한 번만 펼친다. [Cargo의 트리와 역방향 조회](https://doc.rust-lang.org/cargo/commands/cargo-tree.html)

```text
app
├── ui 0.2.0
│   └── core 1.0.0
└── storage 0.1.0
    └── core 1.0.0 (shared)
```

- `pgy tree --why core`는 `core`를 쓰는 쪽에서 조회한다. 예제에서는 `app → ui → core`와 `app → storage → core`가 모두 보인다. 이름만으로 대상을 하나로 정할 수 없으면 후보의 버전과 출처를 보여준다.
- 서로 양립할 수 없는 버전 요청은 `pgy package`에서 거부하고, 양쪽 요청 버전과 의존 경로를 진단에 담는다. `pgy tree`에서 lock이 없거나 manifest와 어긋난 경우에는 `pgy package`를 안내한다.
- 첫 검증은 공통 패키지를 공유하는 두 경로다. 잠긴 그래프에서 `core` 노드 한 개, 트리의 두 간선, 역방향 조회의 두 경로를 확인한다. 오래된 lock은 거부하고, 트리 조회 전후의 lock 바이트는 동일해야 한다.
