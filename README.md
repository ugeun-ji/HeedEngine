# HEED Engine

**H**andle · **E**CS · **E**xplicit order · **D**eterministic

직접 구현한 ECS와 RHI 위에 올린 개인용 C++20 게임 엔진입니다. 외부 라이브러리를 쓰지 않습니다(Win32, D3D12만 사용).
지금은 몬스터 1만 마리가 두 팀으로 싸우는 데모(Sandbox)로 엔진을 검증하고 있습니다.

## 엔진 철학

HEED는 "많은 것을 잘 처리하는 엔진"보다 **무슨 일이 언제 왜 일어나는지 코드와 로그만 보고 알 수 있는 엔진**을
목표로 합니다. 이름의 네 글자가 그 방법입니다.

### H — Handle: 포인터 대신 번호표

엔티티, 버퍼, 파이프라인, 메시를 모두 `HHandle<Tag>`(슬롯 번호 `Index` + 발급 회차 `Gen`)로 다룹니다.

- 슬롯이 재사용되면 회차가 올라가서 옛 핸들은 **자동으로 무효**가 됩니다. 죽은 대상을 가리키는 포인터 문제가 없습니다.
  예를 들어 `HTarget{ HEntity Who }`는 대상이 죽으면 `IsAlive`가 false가 될 뿐, 아무것도 깨지지 않습니다.
- `Tag` 타입이 달라서 엔티티 핸들과 버퍼 핸들을 섞어 쓰면 컴파일 오류가 납니다.
- 핸들은 값(정수 두 개)이라 복사, 저장, 스레드 간 전달이 자유롭습니다.

### E — ECS: 데이터와 로직을 나눈다

- **엔티티**는 데이터가 없는 번호표입니다. **컴포넌트**는 순수 데이터 구조체입니다. **시스템**은 함수입니다.
- 컴포넌트는 타입별 sparse set(`HStore<T>`)에 빈틈없이 연속으로 저장되어 순회가 빠릅니다.
- 한 개만 있는 데이터(설정, 입력, 시간, 카메라)는 **리소스**입니다(`SetResource` / `Resource`).
- 시스템끼리는 직접 호출하지 않고 **이벤트 큐**로 말합니다. 보내는 쪽은 쌓기만 하고, 받는 쪽이 정해진 스테이지에서
  한꺼번에 처리합니다. 즉시 호출되는 델리게이트가 없으니 "누가 언제 불렀나"를 추적할 일이 없습니다.
  예: 공격은 `HDamageEvent`를 내기만 하고, 체력은 `Health.ApplyDamage`만 깎습니다.
- EnTT나 flecs 같은 라이브러리를 쓰지 않고 직접 구현합니다. 필요한 기능만 있고, 전부 읽을 수 있는 분량입니다.

### E — Explicit order: 실행 순서는 사람이 정한다

- 자동 의존성 분석, 자동 병렬 스케줄러가 없습니다. **스테이지 순서 + 스테이지 안에서 추가한 순서 = 실행 순서**입니다.
- 순서는 언리얼 TickGroup 같은 스테이지로 크게 나누고, 모듈은 자기 시스템을 알맞은 스테이지에 꽂기만 합니다.
  전체 순서와 시스템별 시간은 `HSchedule::LogStats()` 로그로 한눈에 봅니다.
- 실수는 조용히 넘기지 않습니다. 없는 스테이지에 시스템을 추가하면 바로 멈춥니다.
- 엔티티 생성·삭제도 정해진 시점에만 반영됩니다. 생성은 다음 `BeginPlay`에서 보이고, 삭제는 예약해 두었다가
  `EndPlay`가 끝날 때 한꺼번에 처리합니다. 순회 도중 표가 바뀌는 일이 없습니다.

### D — Deterministic: 같은 입력이면 같은 결과

- 게임 시뮬레이션은 **고정 스텝**(`FixedUpdate`, 기본 1/60초)에서만 돕니다. 화면은 직전 스텝과 현재 스텝 사이를 보간해서
  부드럽게 보여 줍니다.
- 난수는 시드가 정해진 `HRandom` 리소스 하나만 씁니다. 같은 시드 + 같은 호출 순서 = 같은 결과입니다.
- 검증 방법이 정해져 있습니다. `--steps N`으로 정확히 N스텝을 돌린 결과(킬 수)가 Debug/Release, 렌더 스레드 사용 여부,
  저지연 모드와 관계없이 같아야 합니다. 렌더링, 스레딩, 지연 최적화가 게임 결과를 바꾸면 버그입니다.

### 그 밖의 원칙

- **단순하고 직접 검증할 수 있는 방법을 고릅니다.** "영리한" 관용 기제보다, 로그나 화면으로 바로 확인되는 방법이 낫습니다.
- **엔진은 게임을 모릅니다.** 엔진 스테이지(First, Update, PostUpdate ...)에는 게임 개념이 없습니다. "타겟", "공격",
  "팀" 같은 개념은 Gameplay 라이브러리에, 이 데모에만 있는 규칙은 Sandbox에 둡니다. 범용으로 쓸 만한 것은 아래 계층으로
  내리고, 게임 전용 코드가 엔진 위로 올라가지 않게 합니다.
- **모듈은 스스로 완결됩니다.** 모듈 하나가 자기 컴포넌트·리소스·시스템을 모두 등록하고, 필요한 모듈은 직접 끌어옵니다.
  게임은 원하는 모듈을 고르기만 합니다.
- **구조를 먼저, 최적화는 나중에.** 렌더 스레드 분리는 지금 성능 때문이 아니라 앞으로의 구조를 위해 했습니다.
  시뮬레이션 LOD처럼 당장 필요 없는 것은 넣지 않되, 나중에 붙일 수 있게 길을 막지 않습니다
  (예: "모든 엔티티가 매 프레임 갱신된다"는 가정을 시스템에 넣지 않습니다).
- **외부 의존성을 최소로.** 창은 SDL 없이 Win32로 직접, 그래픽은 RHI 위에 백엔드를 직접 씁니다.
- **이름은 구현이 아니라 설계 특징으로 짓습니다.** 엔진 이름도 "D3D12 엔진"이 아니라 HEED입니다.

### 주요 결정과 이유

| 결정 | 이유 |
|---|---|
| 그리기 공통 컴포넌트 `HPrimitive` + 종류별 `HMeshRenderer`로 나눔 (한 컴포넌트에 종류 enum을 넣지 않음) | 하나로 합치면 쿼리로 종류를 구분할 수 없고, 새 종류를 추가할 때마다 엔진 구조체와 switch를 고쳐야 함. Bevy의 Visibility + Mesh3d와 같은 방식 |
| 메인 월드와 렌더 월드를 분리하고, 만나는 곳은 Extract 하나 | 동기화 지점이 하나라 데이터 경합을 따질 곳도 하나. 렌더 스레드는 게임 상태를 볼 수 없음 |
| 렌더 스레드를 쓰면서도 저지연 페이싱, 스왑체인 대기, late latch를 둠 | 파이프라인을 깊게 하면 입력 → 화면 지연이 늘어남. 측정 결과 입력 후 대기 0.18ms(저지연) vs 8.67ms(파이프라인) |
| 이벤트 수명 = 스케줄 한 번 | 이벤트가 쌓이거나 다음 프레임으로 새어 나가지 않음 |
| `Destroy`는 예약, 실제 삭제는 `EndPlay` 끝 | 순회 중 저장소 변경 금지 규칙을 지키고, 삭제 직전에도 컴포넌트를 읽을 수 있게 함(리스폰, 연출) |
| 모든 타입에 `H` 접두사, 인터페이스도 `H` | 엔진 타입이 한눈에 구분됨. Win32 `HWND` 류와 모양이 겹치는 단점은 알고 고름 |
| RHI는 DX12/Vulkan 모양 | 현대 API 모양에 맞춰 두면 Vulkan 백엔드를 붙이기 쉽고, GL은 그 아래로 맞춤 |

### 언리얼과 대응

언리얼을 아는 사람을 위한 대략적인 대응표입니다.

| 언리얼 | HEED |
|---|---|
| AActor / UActorComponent | 엔티티 + 컴포넌트 구조체 |
| Tick, TickGroup | 시스템, 스테이지 |
| BeginPlay / EndPlay | `BeginPlay` / `EndPlay` 스테이지 + `W.Spawned()` / `W.Despawning()` |
| UPrimitiveComponent | `HPrimitive` (공통) + `HMeshRenderer` (종류별) |
| 델리게이트 | 이벤트 큐 (`W.Events<T>()`) |
| 서브시스템, 싱글턴 | 리소스 (`W.Resource<T>()`) |
| 게임 스레드 / 렌더 스레드, 씬 프록시 | 메인 월드 / 렌더 월드, Extract |
| FMeshBatch | `HDrawItem` |
| 플러그인 모듈 | `HApp::AddModule` |

### 코드를 추가할 때

1. 새 데이터는 컴포넌트(엔티티별) 또는 리소스(하나뿐)로 만듭니다. 컴포넌트에 로직(멤버 함수로 상태 변경)을 넣지 않습니다.
2. 새 로직은 시스템으로 만들고 알맞은 스테이지에 `AddSystem`합니다. 다른 시스템을 직접 부르지 않고 이벤트를 냅니다.
3. 관련된 것을 모듈 하나로 묶고, 헤더 주석에 `[스테이지] 시스템 이름 : 하는 일`을 적습니다.
4. 게임플레이 시뮬레이션은 `FixedUpdate`에서, 난수는 `HRandom`만 씁니다. 바꾼 뒤 `--steps` 결과가 그대로인지 확인합니다
   (의도적으로 규칙을 바꾼 경우는 기준값을 새로 적습니다).
5. 렌더 쪽은 Extract에서 메인 월드를 읽어 렌더 월드에 복사하고, Render 스케줄에서는 렌더 월드만 봅니다.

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
