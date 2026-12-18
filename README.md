# HEED Engine

**H**andle · **E**CS · **E**xplicit order · **D**eterministic

직접 구현한 ECS와 RHI 위에 올린 개인용 C++20 게임 엔진입니다. 외부 라이브러리를 쓰지 않습니다(Win32, D3D12만 사용).
지금은 몬스터 1만 마리가 두 팀으로 싸우는 데모(Sandbox)로 엔진을 검증하고 있습니다.

## 설계 원칙

- **핸들**: 엔티티, 버퍼, 파이프라인, 메시를 모두 `HHandle<Tag>`(슬롯 번호 + 발급 회차)로 다룹니다.
  슬롯이 재사용되면 회차가 올라가서 옛 핸들이 자동으로 무효가 됩니다. 포인터를 들고 있지 않습니다.
- **ECS 직접 구현**: EnTT나 flecs를 쓰지 않습니다. 컴포넌트는 타입별 sparse set(`HStore<T>`),
  싱글턴 데이터는 리소스(`SetResource`/`Resource`), 시스템 간 통신은 한 스텝 동안만 사는 이벤트 큐입니다.
- **명시적 순서**: 자동 의존성 분석이나 자동 스케줄러가 없습니다. 스테이지 순서와 스테이지 안의 추가 순서가 곧
  실행 순서입니다. 전체 순서는 `HSchedule::LogStats()` 로그로 확인합니다.
- **결정성**: 고정 스텝 시뮬레이션과 시드가 정해진 `HRandom` 리소스를 씁니다. 같은 스텝 수를 돌리면
  Debug/Release, 렌더 스레드 사용 여부와 관계없이 결과(킬 수)가 같아야 합니다.
- **단순하고 직접적인 해법**: 관용적인 엔진 기제보다 읽고 검증하기 쉬운 코드를 우선합니다.

## 빌드와 실행

요구 사항: Windows, Visual Studio 2022(C++ 데스크톱 워크로드), D3D12를 지원하는 GPU.

CMake는 VS에 들어 있는 것을 씁니다(PATH에 없으면 전체 경로로 실행).

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -S . -B Build -G "Visual Studio 17 2022" -A x64
& "...\cmake.exe" --build Build --config Release
```

- 생성된 `Build\Heed.sln`을 VS로 열어도 됩니다. 시작 프로젝트는 `Sandbox`입니다.
- 셰이더 폴더 경로(`HEED_SHADER_DIR`)가 CMake 생성 시점의 절대 경로로 박힙니다.
  저장소 폴더를 옮기거나 이름을 바꾸면 `Build` 폴더를 지우고 다시 생성해야 합니다.
- 링크 중 `LNK1163`(COMDAT) 오류가 나면 `--clean-first`로 다시 빌드합니다.
- Debug 빌드는 D3D12 디버그 레이어를 켭니다.

실행 파일: `Build\Sandbox\<Config>\Sandbox.exe`. 로그는 exe 옆 `Heed.log`에 남습니다(디버그 레이어 경고 포함).

### 명령줄 옵션

| 옵션 | 설명 |
|---|---|
| `--frames N` | N프레임 후 종료 |
| `--seconds N` | N초 후 종료 |
| `--steps N` | 고정 스텝을 정확히 N번 돈 뒤 종료 (결정성 확인용으로 가장 정확함) |
| `--single-thread` | 렌더 스레드를 쓰지 않고 같은 코드를 메인 스레드에서 실행 |
| `--no-low-latency` | 저지연 페이싱 끄기 (처리량 우선) |

### 조작 (Sandbox)

| 입력 | 동작 |
|---|---|
| 우클릭 드래그 | 시점 회전 |
| W/A/S/D, Q/E | 이동, 아래/위 (Shift = 빠르게) |
| I | 고정 스텝 보간 켜기/끄기 |
| L | 카메라 late latch 켜기/끄기 |
| C | 절두체 컬링 켜기/끄기 |
| Esc | 종료 |

## 폴더 구조

```
CMakeLists.txt          루트. Engine -> Gameplay -> Sandbox
Engine/                 HeedEngine (정적 라이브러리). 게임 개념을 모른다
  Core/                 핸들, 엔티티 풀, 컴포넌트 저장소, 이벤트, 월드, 스케줄, 수학, 난수, 로그
  Platform/             Win32 창, 타이머, 파일
  App/                  HApp: 메인 루프, 스케줄 4개, 월드 2개, 렌더 스레드, 모듈 등록
  Scene/                HTransform, HPreviousTransform (보간용)
  Render/               카메라, 렌더러 공통(뷰, 그리기 목록), 메시, 인스턴싱 메시 렌더러
  RHI/                  그래픽 API 공통 인터페이스 (DX12/Vulkan 모양)
  RHI_D3D12/            D3D12 백엔드
Gameplay/               HeedGameplay (정적 라이브러리). 범용 게임플레이 모듈
  Gameplay/             GameplayStages, Movement, Health, Combat
Sandbox/                데모 실행 파일. 이 게임에만 있는 규칙(BattleGame)과 외형(BattleRender)
Shaders/                HLSL (현재 Mesh.hlsl 하나, 런타임 컴파일)
```

계층 규칙: Engine은 Gameplay를 모르고, Gameplay는 Sandbox를 모릅니다. 범용으로 쓸 수 있는 것은 아래 계층으로 내립니다.

## 핵심 개념

### 월드 (`Core/World.h`)

- `Create()`는 즉시 생성합니다. 새 엔티티는 다음 `BeginPlay` 스테이지에서 `W.Spawned()`에 나옵니다.
- `Destroy()`는 예약만 합니다. 다음 `EndPlay` 스테이지에서 `W.Despawning()`에 나오고(컴포넌트를 아직 읽을 수 있음),
  `EndPlay`가 끝나면 실제로 지워집니다.
- `W.Each<A, B>(Fn)`, `W.EachIn<A>(List, Fn)`로 순회합니다. const 버전도 있습니다(Extract에서 메인 월드 읽기용).
- `W.Events<T>()`로 이벤트를 발행·구독합니다. 이벤트는 스케줄 한 번이 끝나면 비워집니다.

### 스케줄과 스테이지 (`Core/Schedule.h`, `App/App.h`)

`HApp`에 스케줄이 4개 있습니다.

| 스케줄 | 스레드 | 월드 | 스테이지 |
|---|---|---|---|
| Update | 메인 | 메인 | First → PreUpdate → Update → PostUpdate → Last (가변 Dt) |
| FixedUpdate | 메인 | 메인 | First → BeginPlay → PreUpdate → Update → *[Gameplay.\*]* → PostUpdate → EndPlay → Last |
| Extract | 메인 | 메인(읽기) → 렌더 | Extract |
| Render | 렌더 | 렌더 | First → Prepare → BeginPass → MainPass → EndPass → Last |

- `AddStage(이름, After)`로 스테이지를 정의하고 `AddSystem(스테이지, 시스템 이름, 함수)`로 시스템을 꽂습니다.
  없는 스테이지에 추가하면 치명적 오류로 멈춥니다(조용히 무시하지 않음).
- 게임플레이 스테이지 `Gameplay.Decide → Move → Act → Resolve → Cleanup`은 `GameplayStagesModule`이
  FixedUpdate의 `Update` 바로 뒤에 끼워 넣습니다.

### 모듈 (`HApp::AddModule`)

모듈은 컴포넌트·리소스·시스템을 한 묶음으로 등록하는 함수(`bool(HApp&)`)입니다. 같은 이름은 한 번만 빌드되므로,
모듈은 의존 모듈을 직접 `AddModule`로 부릅니다. 예: `Battle` → `Combat` → `Movement`, `Health`, `GameplayStages`.
각 모듈 헤더 주석에 어느 스테이지에 어떤 시스템을 꽂는지 적혀 있습니다.

### 두 월드와 렌더 스레드

- **메인 월드**: 게임 상태. 메인 스레드만 만집니다.
- **렌더 월드**(`HApp::GetRenderWorld`): 렌더 데이터와 GPU 리소스 핸들. 렌더 스레드가 읽습니다.
- 두 월드가 만나는 곳은 **Extract 스케줄 하나**입니다. Extract 동안 렌더 스레드는 쉬고 있고,
  `Ctx.MainWorld`(const)에서 읽어 `Ctx.W`(렌더 월드)에 씁니다. 동기화 지점은 여기 한 곳뿐입니다.

한 프레임 흐름은 `App/App.h`의 `HApp` 위 주석에 정리되어 있습니다.

### 지연 줄이기

1. **저지연 페이싱**: 렌더 스레드가 끝날 즈음 시뮬레이션이 끝나도록 입력 샘플 시점을 늦춥니다(Reflex 방식).
2. **스왑체인 대기**: `FRAME_LATENCY_WAITABLE` + `MaxFrameLatency = 1`.
3. **카메라 late latch**: 렌더 스레드가 `BeginFrame` 뒤 커서 추가 이동(`HLateInput`)을 시점 회전에만 다시 반영합니다.

메인 스레드의 모든 대기는 창 메시지를 처리하면서 기다립니다(`MsgWaitForMultipleObjects`). Present/ResizeBuffers가
창 스레드에 메시지를 보낼 수 있어서, 막힌 채로 기다리면 교착되기 때문입니다.

### 고정 스텝 보간

`HPreviousTransform`을 FixedUpdate `First`에서 스냅샷하고, Extract에서 `HFixedTime.Alpha`로 보간합니다.

### 렌더링 (`Render/`)

- 그려지는 엔티티 = `HTransform` + `HPrimitive`(공통 계약: 보이기 여부) + 종류별 렌더러 컴포넌트(`HMeshRenderer`).
  언리얼 `UPrimitiveComponent`를 ECS식으로 나눈 형태입니다(Bevy의 Visibility + Mesh3d와 같은 방식).
- `Engine.Renderer` 모듈: 메인 뷰(`HMainView`), 절두체, 그리기 목록(`HDrawList`)을 관리하고 메인 패스에서 그립니다.
- `Engine.MeshRender` 모듈: 같은 메시끼리 묶어 인스턴싱, 절두체 컬링 후 메시당 드로우 1회.
  내장 메시 `HBuiltinMeshes{Cube, Sphere, Plane}`. `CreateMesh`는 지금 `Run` 전(모듈 빌드 중)에만 가능합니다.
- `Engine.FlyCamera` 모듈: 자유 비행 카메라(`HCamera` 리소스).
- 정점 슬롯 규약: 0 = 메시 정점, 1 = 인스턴스 데이터. 좌표계는 왼손, 앞면은 시계 방향입니다.

### RHI (`RHI/RHI.h`)

DX12/Vulkan 모양의 인터페이스입니다(커맨드 리스트, PSO, 푸시 상수). 리소스는 핸들로 다루고,
삭제는 GPU가 다 쓸 때까지 백엔드가 미룹니다. 지금은 모든 버퍼가 항상 매핑된 업로드 메모리이고,
셰이더는 `D3DCompile`로 런타임 컴파일합니다(sm5.1).

## 명명 규칙

- 모든 타입에 `H` 접두사: `HWorld`, `HEntity`, `HTransform`, `HHandle<Tag>`.
  인터페이스도 `I` 대신 `H`(`HDevice`, `HCommandList`), 내부 추상 클래스는 `Base`(`HStoreBase`).
  Win32 `HWND` 같은 이름과 모양이 겹치는 것은 알고 고른 규칙입니다.
- 네임스페이스 `heed`, `heed::rhi`. 파일명·함수명·모듈/시스템 이름 문자열에는 접두사를 붙이지 않습니다.
- 모듈/시스템 이름은 `모듈.시스템` 형식입니다(`Combat.Chase`, `Engine.Input`).
- 한 줄 120칸, 블록 뒤에 오는 `if`/`return` 앞에는 빈 줄을 둡니다.

## 현재 상태와 다음 할 일

되어 있는 것:
- 코어 ECS, 스케줄·스테이지, 모듈, 엔티티 수명주기(BeginPlay/EndPlay)
- 고정 스텝 + 보간, 렌더 스레드 분리, 저지연 페이싱, late latch
- D3D12 백엔드, 인스턴싱 메시 렌더링(큐브·구·평면), 절두체 컬링
- 데모: 몬스터 1만 마리 이동·타겟·공격·사망·리스폰. Release 시뮬레이션 약 0.45ms/스텝(RTX 4070)
- 결정성 기준값: `--steps 1200` 킬 2343, `--steps 600` 킬 403 (세 실행 모드, Debug/Release 모두 같아야 함)

아직 없는 것:
- Vulkan, OpenGL 백엔드 (순서: D3D12 → Vulkan → OpenGL)
- DXC 오프라인 셰이더 컴파일(HLSL 하나 → DXIL/SPIR-V)
- 회전, 부모-자식 계층, 그림자 패스, 텍스처, 런타임 메시 생성, 상주형 렌더 씬
- 시뮬레이션 LOD (나중에 붙일 수 있게, "모든 엔티티가 매 프레임 갱신된다"는 가정을 시스템에 넣지 않습니다)
