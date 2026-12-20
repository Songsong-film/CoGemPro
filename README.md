# CoGem Pro 1.5.0 사용 설명서

> 이 플러그인은 Anthropic의 Claude를 이용해 제작했습니다.

DaVinci Resolve용 OpenFX 필름 에뮬레이션 플러그인입니다. 카메라 영상(로그나 Rec.709)에 필름의 색, 프린트, 할레이션, 그레인, 블룸, 먼지, 위브를 입히고, 23개의 룩 프리셋(필름 룩 15개, 오리지널 룩 8개), 별도의 농도 기반 Physical Film Engine, LUT 생성 기능을 제공합니다. 1.1부터는 일반 카메라 영상을 가정용 캠코더(Hi8, MiniDV, VHS-C, HDV) 느낌으로 바꾸는 **Camcorder 모드**도 있습니다.

## 목차
1. [소개와 상태](#1-소개와-상태)
2. [설치와 제거](#2-설치와-제거)
3. [빠른 시작](#3-빠른-시작)
4. [처리 흐름과 Mode](#4-처리-흐름과-mode)
5. [컨트롤 설명](#5-컨트롤-설명)
6. [Look 프리셋](#6-look-프리셋)
7. [필름 스톡](#7-필름-스톡)
8. [Source 색공간](#8-source-색공간)
9. [필름 포맷과 LUT 제너레이터](#9-필름-포맷과-lut-제너레이터)
10. [GPU 가속과 문제 해결](#10-gpu-가속과-문제-해결)
11. [팁과 알려진 한계](#11-팁과-알려진-한계)
12. [저장된 프로젝트와 호환성](#12-저장된-프로젝트와-호환성)
13. [개발자용: 빌드, 테스트, 서명](#13-개발자용-빌드-테스트-서명)
14. [변경 내역](#14-변경-내역)
15. [면책과 상표](#15-면책과-상표)
16. [Physical Film Engine](#16-physical-film-engine-131)

## 1. 소개와 상태
- **독자 구현**입니다. Filmbox Pro 3.4 사용자 가이드의 메뉴 구조(Mode / Source / Camera / Negative / Lab / Print / Display)를 참고했지만, Filmbox, Dehancer, DaVinci Resolve의 Film Look Creator의 코드나 내부 데이터는 쓰지 않았습니다(할레이션의 모양만 Film Look Creator의 출력 화면을 보고 맞췄습니다). 그래서 **결과가 그 제품들과 같지는 않습니다.**
- **필름 스톡은 측정 기반 프로파일이 아니라 스타일 근사값입니다.** 현재 Stock 모델은 채널별 log-exposure 기울기/색 편향, fog, 채널 혼합 행렬, 채도 및 그레인·할레이션 배율을 조합합니다. 제조사 sensitometric curve, spectral sensitivity/dye-density curve, 실제 스캔의 색상 패치 및 그레인 측정값을 스톡별로 피팅한 데이터는 아닙니다. 따라서 필름 이름은 룩의 방향을 설명하며 실제 필름과의 정량적 일치나 동일한 결과를 보장하지 않습니다.
- **할레이션은 Film Look Creator를 기준으로 맞췄습니다.** Rec.709 프레임 2장에서 Film Look Creator가 더하는 빛(거리별 세기, 색, 밝은 면의 바깥쪽에만 생기는 점)을 측정해 기본값을 맞췄습니다. 근거와 수치는 `docs/HALATION_CALIBRATION.md`에 있습니다. 같은 결과가 되도록 만든 것이 아니라 비슷한 모양이 되도록 맞춘 것입니다.
- **확인한 것과 확인하지 못한 것**
  - 자동 테스트로 확인: 필름 엔진의 색 처리와 그레인, 할레이션, LUT 생성(`tests/test_engine.cpp`), GPU 커널이 CPU 결과와 같은지(GPU 없이 C++로 흉내 내어 확인, `tests/test_gpu.cpp`), CUDA와 Metal 변환본(`tests/run_dialect_tests.sh`), 엔진 테스트의 Windows 실행(GitHub Actions 로그). GitHub Actions는 세 OS에서 빌드와 테스트를 하도록 설정되어 있으며 실행 결과는 저장소의 Actions 탭에서 확인합니다.
  - 자동 테스트로 확인하지 못함: **실제 GPU 드라이버(CUDA / OpenCL / Metal)에서의 실행**, Resolve의 모든 버전과의 연결, 실제 속도. 이런 문제는 시작할 때의 GPU 자체 테스트가 막아 주지만(10장), 환경에 따라 다를 수 있습니다.

## 2. 설치와 제거
설치 파일은 GitHub Actions가 만든 Artifacts에서 받거나, 직접 빌드합니다(13장).

| 운영체제 | 설치 | 설치 위치 |
|---|---|---|
| Windows | `CoGemPro-Setup-1.5.0.exe` 실행 | `C:\Program Files\Common Files\OFX\Plugins\CoGemPro.ofx.bundle` |
| macOS | `CoGemPro-1.5.0.pkg` 실행(또는 `sudo ./installer/install.sh`) | `/Library/OFX/Plugins/CoGemPro.ofx.bundle` |
| Linux | `sudo dpkg -i cogem-pro_1.5.0_amd64.deb`(또는 `sudo ./installer/install.sh`) | `/usr/OFX/Plugins/CoGemPro.ofx.bundle` |

- **제거**: Windows는 앱 제거(설정 > 앱), macOS와 Linux는 `sudo ./installer/uninstall.sh` 또는 위 번들 폴더를 삭제합니다.
- **OpenFilm Emulator에서 이름이 바뀐 경우**: 번들 이름이 `OpenFilmEmulator.ofx.bundle`에서 `CoGemPro.ofx.bundle`로 바뀌었고 **내부 플러그인 ID도 `com.openfilm.FilmEmulator`에서 `com.cogem.CoGemPro`로 바뀌었습니다.** 그래서 OpenFilm Emulator로 저장한 프로젝트의 노드는 CoGem Pro와 연결되지 않으므로 다시 적용해야 합니다(파라미터 이름은 그대로입니다). 설치 프로그램은 예전 번들을 지우지 않습니다. 예전 `OpenFilmEmulator.ofx.bundle`을 지우지 않으면 두 플러그인이 함께 보이고, 예전 이름은 Resolve가 만든 `OFXPluginCacheV2.xml`에 남아 있을 수 있습니다.
- **개발 중에 설치했던 이전 빌드**(버전 표기가 2.0.0이었던 것)는 **먼저 제거**한 뒤 1.0.0을 설치하세요. 1.0.0은 번호만 낮아졌을 뿐 같은 플러그인이라, 두 개가 남아 있으면 Resolve가 번호가 높은 쪽을 쓸 수 있습니다. Linux에서 `.deb`를 덮어 설치할 때 다운그레이드 경고가 나오면 `sudo dpkg -i --force-downgrade ...`를 사용합니다.
- 서명하지 않은 설치 파일은 Windows SmartScreen이나 macOS Gatekeeper 경고가 뜹니다. 서명 방법은 `docs/SIGNING.md`에 있습니다.
- 설치 후 **Resolve를 다시 시작**하세요.

## 3. 빠른 시작
**Film Engine 선택:** 기본값은 **Physical density**입니다(1.4.1까지는 Look-based). **Look-based**는 기존 룩 처리 경로입니다. **Physical density**를 선택하면 기존 67개 필름 프리셋 중 선택한 스톡의 특성을 공통 네거티브 농도 모델로 변환해 처리하고, 프린트/스캔 단계를 거칩니다. Physical density에서도 Negative 메뉴의 필름 스톡 선택을 그대로 사용하며, CUDA·OpenCL·Metal GPU 경로를 지원합니다. 프로파일 값은 기존 룩 파라미터에서 변환한 근사값이며 실측 감광곡선은 아닙니다(16장 참고).

1. Color 페이지 > Effects > OpenFX > CoGem Pro > **CoGem Pro**를 노드에 적용합니다.
2. **Source**를 영상의 색공간에 맞춥니다(8장). 일반 Rec.709 영상은 `Rec.709 Gamma 2.4 / Rec.709`입니다. 타임라인의 출력 색공간에 맞게 **Display**(Display 그룹의 Output)도 확인하세요.
3. **Look** 메뉴에서 룩을 고르거나, 메뉴 아래의 **`< Previous Look` / `Next Look >`** 버튼으로 룩을 하나씩 넘겨 봅니다. 룩을 고르면 그 룩의 값이 실제 파라미터에 기록되므로, 고른 뒤 슬라이더로 자유롭게 다듬을 수 있습니다. 값을 하나라도 바꾸면 Look 메뉴는 **Custom**으로 바뀝니다(바꾼 값은 그대로 유지).
4. 필요하면 Halation, Grain, Bloom 등의 세기를 조절합니다. 기본적으로 할레이션은 **밝은 면의 바깥쪽 가장자리에 호박색 띠**로 생기고, 그레인은 Style 250D, Gauge 35mm입니다.
5. 같은 색감을 다른 곳에서 쓰려면 맨 아래 **LUT Generator**에서 `.cube` 파일을 만듭니다(9장).

## 4. 처리 흐름과 Mode
카메라 → 네거티브(여기서 스톡과 함께 할레이션, 아우라, 블룸, 그레인, 먼지, 위브 등도 적용) → 랩 → 프린트 → 디스플레이 순서로 처리합니다.

| Mode | 동작 |
|---|---|
| Full | 카메라 → 네거티브 → 랩 → 프린트 → 디스플레이 전체 |
| Negative | 프린트 이전까지만 처리. 출력은 DaVinci Intermediate 로그(Rec.709 게이머트)로 인코딩된 "네거티브 스캔" |
| Print | 위 Negative 출력(DaVinci Intermediate)을 받아 프린트와 디스플레이만 처리. 입력 감마가 정해져 있어 Source 메뉴는 숨겨집니다 |
| **Halation & Grain Only** | 색 처리를 전부 끄고 **Halation, Aura, Grain, Dust, Bloom, Gate Weave, Film Breath, Acutance만** 적용 |
| **Camcorder** | 필름 처리를 모두 건너뛰고 카메라 → **캠코더(비디오 톤, 해상도, 윤곽 강조, 색 번짐, 비디오 노이즈, 인터레이스)** → 디스플레이로 처리(1.1에서 추가) |

- **Halation & Grain Only 모드의 색공간**: Source 설정과 상관없이 입력을 **Rec.709 (감마 2.4)**로 보고 처리한 뒤 같은 Rec.709로 되돌려 출력합니다(Source 메뉴는 이 모드에서 비활성화됩니다). 효과를 모두 끄면 출력이 입력과 같습니다(자동 테스트 확인). 로그 영상에 쓰려면 이 노드를 Rec.709로 변환된 지점(예: Color Space Transform 뒤)에 두세요.
- **두 노드 워크플로**: 노드 1 = Negative, 사이에서 그레이딩, 노드 2 = Print. 두 노드 결과는 단일 Full 노드와 같게 나옵니다(자동 테스트 확인). 그레인, 할레이션, 랩은 노드 1 쪽에서 적용됩니다.
- 그레인과 할레이션은 장면 밝기에 따라 달라지므로, 앞쪽 노드에서 밝기를 바꾸면 질감도 달라집니다.
- **Camcorder 모드**: Source로 입력을 읽고, Camera(Exposure, Temp, Tint)와 Camcorder 그룹만 적용한 뒤 Display의 Output으로 내보냅니다. Negative, Halation, Bloom, Grain, Weave & Breath, Lab, Acutance, Print의 설정은 이 모드에서 쓰이지 않습니다. Camcorder 그룹의 컨트롤은 이 모드에서만 활성화됩니다.

## 5. 컨트롤 설명
화면의 이름 그대로 정리했습니다. 범위와 기본값은 프로그램의 파라미터 표에서 자동으로 만들었습니다. 슬라이더는 항상 열려 있어서, 프로파일(Style)을 고른 뒤 그대로 값을 고칠 수 있습니다.

### 기본(맨 위)

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Mode | 메뉴 5개 | Full | 처리 방식. Full / Negative / Print / Halation & Grain Only / Camcorder (4장 참고). |
| Film Engine | 메뉴 2개 | Physical density | 기존 스타일 기반 엔진 또는 별도 농도 기반 Physical density 엔진을 선택합니다. 기존 67개 스톡 모두 이 엔진에서 처리할 수 있습니다. |
| Source | 메뉴 23개 | DaVinci Intermediate / DaVinci Wide Gamut | 입력 영상의 색공간(로그 커브와 게이머트). 반드시 소스에 맞춰야 합니다(8장). Halation & Grain Only에서는 Rec.709 Gamma 2.4 / Rec.709로 고정되어 비활성화됩니다. |
| Use GPU | 켜짐/꺼짐 | 켜짐 | Look-based 및 Physical density 엔진에서 CUDA / OpenCL / Metal GPU 사용. 실패 시 CPU로 폴백합니다. |
| Look | 메뉴 24개 | Custom | 룩 프리셋. 고르면 그 룩의 값이 실제 파라미터에 기록되고, 이후 자유롭게 수정할 수 있습니다(6장). |
| < Previous Look | 버튼 | - | Look 메뉴의 이전 룩으로 넘기고 바로 적용합니다. Custom은 건너뛰고, 처음에서 끝으로 돌아갑니다. |
| Next Look > | 버튼 | - | Look 메뉴의 다음 룩으로 넘기고 바로 적용합니다. 끝에서 처음으로 돌아갑니다. |

### Camera
필름에 들어가기 전의 노출과 색. 기본으로 접혀 있습니다.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Exposure | -4 ~ 4 | 0 | 필름에 들어가는 빛의 양(스톱). +는 밝게. |
| Temp (K) | -2000 ~ 2000 | 0 | 색온도 오프셋(K, 근사). +는 따뜻하게, -는 차갑게. |
| Tint | -100 ~ 100 | 0 | 틴트. +는 마젠타, -는 초록 쪽. |

### Negative
필름 종류와 색역 처리.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Stock | 메뉴 67개 | Neutral | 필름에서 영감을 받은 스타일 프리셋. 채널별 톤 기울기/색 편향, 채널 혼합, 채도, 그레인·할레이션 배율이 달라집니다. 실제 분광 감도나 감광 특성 곡선을 직접 재현하는 측정 기반 프로파일은 아닙니다. |
| Gamut Comp | 0 ~ 1 | 0.5 | 색역 압축 세기. 선명한 색이 표현 범위를 넘을 때 부드럽게 눌러 줍니다. |

### Halation
밝은 부분 가장자리의 빛 번짐. 하위 그룹 Color(번짐의 색), Aura & Remjet(접힘).

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Enabled | 켜짐/꺼짐 | 켜짐 | 할레이션 켜기/끄기. |
| Style | 메뉴 5개 | s35mm | 필름 포맷(9장). 포맷이 클수록 번짐이 화면 대비 작고 약합니다. |
| Radius | 0.25 ~ 4 | 1 | 번짐 반경 배율. |
| Strength | 0 ~ 2 | 1 | 번짐 세기. |
| Sharpness | -1 ~ 1 | 0 | 어느 밝기부터 광원으로 볼지. 0이 보정된 기본값이고, +는 더 밝은 곳만, -는 더 어두운 곳까지 번지게 합니다. |

### Halation > Color
번짐의 색.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Saturation | 0 ~ 2 | 1 | 번짐 색의 채도. 0이면 무채색(흰색) 번짐이 됩니다. |
| Red | 0 ~ 3 | 1 | 번짐의 빨강 밸런스. |
| Green | 0 ~ 3 | 1 | 번짐의 초록 밸런스. |
| Blue | 0 ~ 3 | 1 | 번짐의 파랑 밸런스. |

### Halation > Aura & Remjet
Remjet 종류와 아우라.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Remjet | 메뉴 2개 | Standard | Standard / No Remjet. No Remjet은 안티 할레이션 층이 없는 필름처럼 번짐이 훨씬 강하고 넓습니다. 아우라에는 영향을 주지 않습니다. |
| Aura Strength | 0 ~ 2 | 0 | 아우라(아주 넓고 옅은 빛 번짐) 세기. 기본은 꺼짐(0). |
| Aura Size | 0.25 ~ 4 | 1 | 아우라 크기. |
| Aura Green | 0 ~ 1 | 0.3 | 아우라의 초록 성분. |

### Bloom
헐레이션보다 넓고 부드러운 중립색 번짐. 기본은 꺼짐.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Enable | 켜짐/꺼짐 | 꺼짐 | 블룸 켜기/끄기. 기본은 꺼짐. |
| Gauge | 메뉴 5개 | 35mm | 블룸 포맷. 포맷별로 반경과 세기가 다릅니다. |
| Strength | 0 ~ 2 | 1 | 블룸 세기. |
| Radius | 0.25 ~ 4 | 1 | 블룸 반경 배율. |

### Grain
필름 입자. 위쪽에 Enabled, Style, Gauge, Strength, Size, Saturation이 있고, 하위 그룹 Spatial Characteristics, Tonal Distribution, Channel Mix, Granule Brightness, Dust, Film Damage, Advanced로 나뉩니다. 하위 그룹은 모두 닫힌 채로 시작합니다.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Enabled | 켜짐/꺼짐 | 켜짐 | 그레인 켜기/끄기. |
| Style | 메뉴 3개 | 250D | 그레인 종류(50D / 250D / 500T). ISO가 높을수록 입자가 크고 세집니다. Film Stock이 **Bleach Bypass**일 때는 이 메뉴 대신 아래 Bleach Bypass Style이 나오고, Halation & Grain Only 모드에서는 Bleach Bypass 10% ~ Full까지 함께 고를 수 있는 메뉴(13개)가 나옵니다. |
| Style (Bleach Bypass) | 메뉴 10개 | Bleach Bypass 30% | Film Stock이 Bleach Bypass일 때만 보입니다(Halation & Grain Only 제외). Bleach Bypass 10% ~ Full(10% 단위). 이때는 50D / 250D / 500T 그레인은 나오지 않고 블리치 바이패스 은 입자 그레인만 나옵니다(아래 설명). |
| Gauge | 메뉴 5개 | 35mm | 필름 포맷(8mm / 16mm / 35mm / ff35mm / 65mm). 포맷이 작을수록 입자가 크고 셉니다. Style과 따로 고르며 모든 Style에 적용됩니다. |
| Strength | 0 ~ 3 | 1 | 그레인 세기. |
| Size | 0.25 ~ 4 | 1 | 입자 크기 배율. 1.0보다 크면 입자가 또렷하게 커집니다. 1.0은 기본 크기입니다. |
| Saturation | 0 ~ 2 | 1 | 그레인의 색 양. 1이 기본(약간의 색 입자), 0은 흑백 입자, 2는 색 입자. |

#### Grain > Spatial Characteristics
| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Softness | -1 ~ 1 | 0 | 입자의 부드러움. +는 부드럽고 크게, -는 또렷하고 거칠게(0이 기본). |
| Roughness | -1 ~ 1 | 0 | 입자 덩어리의 거친 정도. +는 큰 덩어리(거친 장)를 더 섞고, -는 고운 장을 더 섞습니다. 거친 장과 고운 장은 분산이 같아 그레인 양은 바뀌지 않고 질감만 바뀝니다. |
| Streaks | 0 ~ 1 | 0 | 넓게 번진 얼룩 같은 입자 무늬를 섞습니다. |
| Desqueeze | 1 ~ 2 | 1 | 입자를 세로 방향으로 늘립니다(1 = 그대로). 아나모픽 영상에서 입자 모양을 맞출 때 사용합니다. |

#### Grain > Tonal Distribution
| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Style | Simple / Smooth | Simple | 세 구간의 그레인 양을 잇는 방식. **Simple**은 그림자 - 중간톤 - 하이라이트를 직선으로 잇고, **Smooth**는 2차식 블렌딩((1-v)² 그림자 + 2v(1-v) 중간톤 + v² 하이라이트)으로 부드럽게 잇습니다. |
| Shadows | -1 ~ 1 | 0 | 어두운 부분의 그레인 양(입자량 x (1 + 값)). |
| Midtones | -1 ~ 1 | 0 | 중간 밝기의 그레인 양(입자량 x (1 + 값)). |
| Highlights | -1 ~ 1 | 0 | 밝은 부분의 그레인 양(입자량 x 0.8 x (1 + 값)). 0이 기본이며 엔진의 기본 하이라이트 양 0.8에 해당합니다. |

#### Grain > Channel Mix
| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Red / Green / Blue | 0 ~ 3 | 1 | 채널별 그레인 양. |

#### Grain > Granule Brightness
노출에 더해지는 그레인 잡음은 양쪽(화면을 밝히는 쪽과 어둡히는 쪽)으로 나뉩니다. 두 슬라이더는 각각 한쪽의 크기를 (1 + 값)배 합니다. 평균 밝기 보정은 양쪽 크기를 그대로 반영합니다.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Bright Granules | -1 ~ 1 | 0 | 밝은 쪽 알갱이의 크기. +는 밝은 알갱이가 더 튀고, -는 줄어듭니다. |
| Dark Granules | -1 ~ 1 | 0 | 어두운 쪽 알갱이의 크기. +는 어두운 알갱이가 더 튀고, -는 줄어듭니다. |

#### Grain > Film Damage
Dust가 먼지만 맡게 되어 머리카락과 스크래치는 이 그룹에 있습니다(Strength와 Dark Dust Mix는 먼지에만 적용되고 머리카락과 스크래치는 항상 진하기 1).

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Hair | 메뉴 4개 | Off | 머리카락 흠집(Off / Light / Normal / Heavy). |
| Scratches | 메뉴 4개 | Off | 세로 스크래치(Off / Light / Normal / Heavy). |
| Damage Gauge | 메뉴 5개 | 35mm | 흠집의 포맷. 작은 포맷일수록 흠집(먼지 포함)이 크고 자주 생깁니다. |

#### Grain > Advanced
| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Grain Model | Exposure / Density | Density | Physical density 엔진에서 그레인이 생기는 자리. **Exposure**는 이전처럼 노출에 그레인을 넣고, **Density**는 현상된 네거티브의 농도에 넣습니다(아래 설명). Look-based 엔진, Halation & Grain Only, Camcorder, Print 모드에서는 쓰이지 않아 비활성화됩니다. |
| Automatic Time Offset | 켜짐/꺼짐 | 켜짐 | 켜면 클립마다 그레인 패턴이 달라지도록 시작 위치를 자동으로 정합니다. 끄면 Time Offset으로 직접 정합니다. |
| Time Offset | 0 ~ 10000 | 0 | 그레인 패턴의 시작 위치. 자동 오프셋이 꺼져 있을 때만 보입니다. |

**Bleach Bypass 그레인(1.4.0)**: Film Stock을 Bleach Bypass로 고르면 그레인도 블리치 바이패스 그레인으로 바뀝니다. 블리치 바이패스는 현상에서 표백을 건너뛰어 은이 염료와 함께 필름에 남습니다. 남은 은 입자는 염료 구름보다 작고 가장자리가 날카로우며 색이 없고, 농도가 높은 곳일수록 많습니다. 퍼센트는 남긴 은의 비율이며, 높을수록 다음처럼 바뀝니다.

- 입자가 세집니다(Full에서 250D 프로파일의 1.6배, 250D와 500T 사이).
- 입자가 작고 또렷해집니다(크기 최대 15% 감소, 가장자리 강조).
- 색이 빠집니다(색 그레인 최대 80% 감소, Full은 거의 흑백 은 입자).
- 밀도가 높은 곳(밝은 부분)에 은 입자가 더 붙습니다.

50D / 250D / 500T 프로파일은 쓰지 않으며(다른 스톡으로 바꾸면 고르던 ISO로 돌아갑니다), Strength · Size · Softness · Saturation · Shadows/Midtones/Highlights 슬라이더는 그대로 곱해집니다. Physical 메뉴의 Negative/Print Bleach Bypass(색과 대비)와는 따로 동작하므로, 현상 효과까지 원하면 함께 올리면 됩니다.

**Grain Model: Density (다음 버전, Physical density 엔진)**: 실제 그레인은 현상된 은 입자와 염료 구름이라, 같은 장면이라도 네거티브의 농도에 따라 그레인이 달라집니다. Exposure 모델은 노출에 잡음을 넣으므로 어느 노출에서나 같은 그레인이 나옵니다. Density 모델은 현상된 네거티브의 농도에 그레인을 넣고, 그 그레인이 실제처럼 프린트나 스캔을 거쳐 보입니다.

- **컬러 필름과 XP2 Super(염료 이미지)**: 노출과다 네거티브는 그레인이 곱고, 노출부족 네거티브는 (그림의 대비에 비해) 거칩니다. 각 층의 빠른 유제(큰 염료 구름)가 처음 농도를 만들고 포화되며, 그 위의 농도는 느린 유제(작은 구름)가 만들기 때문입니다. ILFORD / HARMAN XP2 Super 시트도 노출과다 XP2 네거티브가 더 곱고, 일반 흑백 필름은 반대라고 설명합니다.
- **일반 흑백 필름(은 입자)**: 농도가 높을수록 그레인이 커집니다(Selwyn 관계). 노출과다 네거티브가 더 거칩니다.
- **토(가장 얇은 부분)**: 포그 입자의 그레인이 남아, 깊은 그림자를 끌어올리면 그레인이 드러납니다.
- 중간 회색에서는 두 모델의 그레인 양이 같도록 맞췄으므로 Strength, Gauge, Style, 스톡별 양과 Shadows / Midtones / Highlights, Saturation, Streaks, Bright grains, Bleach Bypass 그레인은 그대로 쓰입니다. 평균 밝기는 넓은 면적의 평균 투과율로 유지됩니다.
- 측정 예(Negative 모드, 그림 대비 대비 그레인): Vision3 500T는 Exposure 모델이 -4 / 0 / +3스톱에서 모두 0.130, Density 모델은 0.150 / 0.121 / 0.103입니다. 네거티브 그레인은 0 → +3스톱에서 Vision3 0.121 → 0.103, XP2 Super 0.060 → 0.050, Tri-X는 0 → +2스톱에서 0.181 → 0.219입니다.
- 한계: 노출에 따른 그레인 모양의 상수(큰 구름이 작은 구름의 10배 농도, 빠른 유제가 회색 농도의 0.8배에서 포화, 포그 바닥)는 추정입니다. 이 스톡들의 데이터시트에는 노출별 입상도 곡선이 없습니다. 스톡별 그레인 양도 아직 이전의 프리셋 값입니다.

**그레인의 동작(1.2.0)**
- **노출을 바꾸지 않습니다.** 실제 필름의 특성 곡선은 그레인을 포함한 넓은 면적의 평균이므로, 그레인이 있어도 화면에 보이는 평균 밝기는 그레인이 없을 때와 같아야 합니다. 그레인은 프린트 커브 앞(네거티브)에 들어가는데, 프린트 커브의 휘어짐 때문에 강한 그레인이 그림자를 밝게(최대 약 +1스톱), 하이라이트를 조금 어둡게 만들었습니다. 이제 픽셀마다 그레인 잡음의 분포에 대해 화면 빛의 기댓값을 계산해 노출을 보정하므로, 세기, 포맷, ISO, Bright grains, Streaks와 상관없이 평균 밝기가 유지됩니다(측정 오차 ±0.04스톱 이내). 보정값은 프레임마다 작은 표로 미리 계산해 속도 저하를 줄였습니다.
- **농도에 따라 질감이 바뀝니다.** 물리 기반 그레인 모델(불리언 모델)에서는 입자가 촘촘할수록 이웃한 점의 상관이 짧아집니다. 이를 따라 밝기 그레인을 거친 장과 고운 장으로 만들고 네거티브 농도에 따라 섞습니다. 얇은 네거티브(장면의 그림자)에서는 입자 덩어리가 드러나고, 짙은 네거티브(하이라이트)에서는 더 곱습니다. 중간 회색의 그레인 크기는 이전과 거의 같습니다.
- **해상도와 상관없이 같은 크기입니다.** 이전에는 그레인 크기가 정수 픽셀로 반올림되어, 같은 설정이라도 1080p에서는 1픽셀 잡음, 4K에서는 설계보다 1.3배 굵게 나왔습니다. 이제 화면 대비 크기가 해상도와 상관없이 같습니다. 그래서 1080p 이하에서는 이전보다 그레인이 조금 부드럽고, 8mm처럼 큰 그레인은 저해상도에서 이전보다 굵게 보일 수 있습니다(원래 설계한 크기).

### Grain > Dust
먼지. 켜기 전에는 Style, Strength, Dark Dust Mix가 회색으로 비활성화됩니다. 머리카락과 스크래치는 Grain > Film Damage에 있습니다.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Enabled | 켜짐/꺼짐 | 꺼짐 | 먼지 켜기/끄기. 기본은 꺼짐. |
| Style | 메뉴 6개 | Normal | 먼지의 양(Minimum ~ Very Heavy). Minimum은 Very Light의 절반 정도이며 크기는 Very Light와 같습니다. 먼지는 프레임마다 위치가 바뀝니다. 먼지의 양은 1.4.0부터 모든 단계에서 이전의 절반입니다. |
| Strength | 0 ~ 2 | 1 | 먼지의 진하기. 1을 넘기면 알갱이 중심이 더 진하고 가장자리가 넓어집니다(진하기는 100%까지). 먼지에만 적용됩니다. |
| Dark Dust Mix | 0 ~ 1 | 0 | 어두운 먼지의 비율. 0은 기본(알갱이의 25%가 어두운 것, 나머지는 밝은 것), 1은 모든 먼지가 어두운 알갱이입니다. 밝은 먼지는 노출에 빛을 더하고, 어두운 먼지는 빛을 가립니다. |

### Weave & Breath
필름이 미세하게 흔들리는 움직임과 노출 변화.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Weave | 메뉴 5개 | Off | 게이트 위브(필름이 미세하게 흔들리는 움직임)의 포맷(Off / 35mm / 16mm / 8mm / 65mm). 가장자리가 보이지 않도록 이미지를 약간 확대합니다. |
| Weave Strength | 0 ~ 2 | 1 | 게이트 위브 세기. |
| Breath | 메뉴 5개 | Off | 필름 브리딩(프레임 간 노출과 색의 미세한 변화)의 포맷(Off / 8mm / 16mm / 35mm / 65mm). 작은 포맷일수록 크게 흔들립니다. |
| Breath Strength | 0 ~ 2 | 1 | 필름 브리딩 세기. |

### Lab
현상소 단계: 색, 대비, 스플릿 톤, 프린터 라이트.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Neutralize | 0 ~ 1 | 0 | 스톡이 만드는 색 치우침을 줄입니다. |
| Richness | -1 ~ 1 | 0 | 색의 풍부함(채도). 채도가 낮은 색에 더 크게 작용합니다. |
| Vibrance | -1 ~ 1 | 0 | 채도가 낮은 색을 주로 올리거나 내리는 스마트 채도. |
| Color Density | -1 ~ 1 | 0 | 색의 농도. +는 짙게, -는 옅게. |
| Contrast | -1 ~ 1 | 0 | 대비. |
| Push/Pull | -2 ~ 2 | 0 | 푸시/풀 현상(스톱). +는 어두운 부분을 올리고 할레이션을 키웁니다. -는 반대입니다. |
| De-Fog | 0 ~ 1 | 0 | 검정을 들어 올려 안개 낀 듯한 느낌을 줍니다. |
| Split Amount | 0 ~ 1 | 0 | 스플릿 톤 양. 0이면 꺼집니다. |
| Split Hue | 0 ~ 360 | 200 | 그림자에 넣을 색상(각도). 하이라이트에는 반대 색이 들어갑니다. 200은 청록(그림자)과 주황(하이라이트). |
| Split Highs | 0 ~ 2 | 1 | 하이라이트 쪽 세기. |
| Split Shadows | 0 ~ 2 | 1 | 그림자 쪽 세기. |
| Split Pivot | -3 ~ 3 | 0 | 그림자와 하이라이트를 나누는 기준 밝기(스톱). |
| Split Deadzone | 0 ~ 3 | 0.5 | 회색 근처에서 스플릿 톤이 거의 작용하지 않는 구간의 폭. |
| Invert Lights | 켜짐/꺼짐 | 켜짐 | 켜면 Light 값이 +일 때 그 색이 더 밝아집니다. 끄면 반대입니다. |
| Light Red | -25 ~ 25 | 0 | 프린터 라이트 빨강(7포인트 = 1스톱). |
| Light Green | -25 ~ 25 | 0 | 프린터 라이트 초록. |
| Light Blue | -25 ~ 25 | 0 | 프린터 라이트 파랑. |

### Acutance
선명도(디테일).

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Fine Detail | -1 ~ 1 | 0 | 세밀한 질감의 선명도. +는 또렷하게, -는 부드럽게. |
| Fine Edge | 0 ~ 1 | 0.5 | 세밀한 질감에서 강한 윤곽 근처의 과한 선명화를 막는 정도(높을수록 제한이 적음). |
| Fine Size | 0.5 ~ 4 | 1 | 세밀한 질감의 크기. |
| Coarse Detail | -1 ~ 1 | 0 | 큰 덩어리(중간 크기 구조)의 선명도. |
| Coarse Edge | 0 ~ 1 | 0.5 | 큰 구조에서 강한 윤곽 근처의 과한 선명화를 막는 정도. |
| Coarse Size | 0.5 ~ 4 | 1 | 큰 구조의 크기. |

### Print
필름을 영상으로 만드는 프린트 단계.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| System | 메뉴 7개 | Kodak 2383 Print Film | Cinema(영화 프린트) / Telecine(텔레시네 곡선) / Linear / Cineon Film Log / Kodak 2383 Print Film / Fujifilm 3513DI Print Film / Kodak Endura Premier Paper. Linear는 프린트 없이 장면 기준 선형값(18% 회색 = 0.18, Output은 원색만 적용), Cineon Film Log는 Kodak Cineon 로그 곡선의 코드값(Output 무시), 프린트 필름 3종은 Physical 엔진과 같은 데이터시트 곡선으로 인화합니다(회색 기준 타이밍). Style과 아래 곡선 항목은 Cinema / Telecine에서만 씁니다. |
| Style | 메뉴 4개 | Standard | 프린트 스타일: Full(가장 강한 대비) / Standard / Extended(하이라이트와 그림자가 부드러움) / Custom(아래 값으로 직접). |
| Tone Curve | -1 ~ 1 | -0.3 | Custom: 톤 커브. |
| Color | 0 ~ 1 | 0.35 | Custom: 프린트가 더하는 색의 양. |
| Neutral Bal | 0 ~ 1 | 0.2 | Custom: 중립 밸런스. |
| Black Point | 0 ~ 1 | 0.7 | Custom: 블랙 포인트. |
| Rolloff | 0 ~ 1 | 0.5 | Telecine: 하이라이트 롤오프. |
| Print Color | 0 ~ 1 | 0 | Telecine: 프린트 색. |
| Tele Black | 0 ~ 1 | 0.3 | Telecine: 블랙 포인트. |

### Camcorder
Mode가 **Camcorder**일 때만 쓰이는 비디오 카메라 처리입니다. 슬라이더는 고른 Style의 값에 곱해지는 배율이라 1이 그 Style의 기본 모양입니다. 크기는 1920 폭 기준 픽셀이라 해상도가 달라도 같은 모양이 됩니다.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Style | 메뉴 4개 | MiniDV | 캠코더 종류. Hi8 / MiniDV / VHS-C / HDV(아래 표). |
| Gamma | Video / Natural | Video | 톤 커브. **Video**는 캠코더의 Rec.709 카메라 커브라 중간 톤이 조금 어둡고 대비가 강한 비디오 느낌입니다. **Natural**은 원본 밝기와 대비를 그대로 두고 Highlight Clip, Black Lift, 흰색 클립만 적용합니다. |
| Softness | 0 ~ 2 | 1 | 휘도 해상도 감소(흐림). 0이면 원본 선명도. |
| Detail | 0 ~ 2 | 1 | 캠코더의 윤곽 강조. 경계에 밝고 어두운 테두리(오버슈트)가 생깁니다. |
| Chroma Bleed | 0 ~ 2 | 1 | 색 해상도 감소. 색이 주로 가로로 번집니다. |
| Noise | 0 ~ 3 | 1 | 비디오 노이즈(프레임마다 바뀜). 어두운 곳일수록 강하고, 색 노이즈는 더 굵습니다. |
| Saturation | 0 ~ 2 | 1 | 채도. |
| Highlight Clip | 0 ~ 1 | 0.5 | 밝은 부분의 압축(니). 높을수록 하이라이트가 일찍 눌리고, 흰색은 항상 비디오처럼 잘립니다. |
| Black Lift | 0 ~ 3 | 1 | 검은색이 들뜨는 정도(페데스탈). |
| Interlace | 0 ~ 1 | 0.25 | 인터레이스 줄무늬. 한 줄 걸러 어두워지며 줄 수는 Style의 주사선 수(SD 480, HDV 1080)를 따릅니다. |

| Style | 특징 |
|---|---|
| Hi8 | 부드러운 아날로그 SD, 중간 정도의 색 번짐과 노이즈 |
| MiniDV | 선명한 디지털 SD, 강한 윤곽 강조, 가로로만 번지는 색(4:1:1) |
| VHS-C | 가장 흐리고 색 번짐과 노이즈가 큼, 검은색이 많이 들뜸 |
| HDV | 초기 HD, 해상도가 높고 윤곽 강조가 강하며 노이즈가 적음 |

캠코더 값은 실제 기기를 측정한 것이 아니라 일반적인 특징을 참고한 근사값입니다. 화면 비율이나 프레임 레이트는 바꾸지 않으므로, 4:3 화면이나 30i 느낌이 필요하면 Resolve의 타임라인 설정이나 다른 노드에서 처리하세요.

### Display
출력 색공간.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Output | 메뉴 4개 | Rec.709 | 출력 색공간: Rec.709 / sRGB / P3-D65 / Rec.2020 PQ. 타임라인의 출력 색공간과 맞추세요. |
| HDR Unroll | 0 ~ 1 | 0 | Rec.2020 PQ 출력에서 하이라이트를 펼칩니다(HDR 전용). |

### LUT Generator
현재 색 처리를 .cube LUT로 저장(9장).

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| LUT Size | 메뉴 3개 | 33 (standard) | LUT 크기: 17(빠름) / 33(표준) / 65(정밀). |
| Save To | 문자 | - | 저장할 .cube 파일 경로. 비워 두면 Documents 폴더(없으면 홈 폴더)에 저장합니다. |
| Generate LUT | 버튼 | - | 지금 설정의 색 처리 부분을 .cube LUT 파일로 저장합니다. |
| Result | 문자 | - | 마지막으로 저장한 위치나 오류 메시지(읽기 전용). |

## 6. Look 프리셋
Look 메뉴를 바꾸거나 `< Previous Look` / `Next Look >` 버튼을 누르면 해당 룩의 값이 파라미터에 기록됩니다. 이미 **키프레임이 있는 파라미터는 건드리지 않습니다.** `Custom`은 아무것도 바꾸지 않는 상태이고 버튼으로 넘길 때 건너뜁니다. 룩을 고른 뒤 **Negative의 Stock을 바꿀 때만** 메뉴가 `Custom`으로 바뀝니다(1.4.1). 할레이션, 그레인, 프린터 라이트 등 다른 항목은 룩을 다듬는 것으로 보고 바꿔도 룩 이름이 유지됩니다.

**모든 룩은 Physical density 엔진으로 동작합니다**(1.4.0). 룩을 고르면 Film Engine이 Physical density로 바뀝니다. 

**필름 룩 15개**(2~16번): 스톡, 할레이션, 그레인, 위브, 먼지만 설정하고 나머지(랩, 블룸, 프린터 라이트 등)는 현재 값을 그대로 둡니다. 프린트는 Physical의 Kodak 2383이 맡으므로 룩에 적힌 Print 항목(Full / Standard / Extended)은 쓰이지 않습니다.

| Look | 내용 |
|---|---|
| Clean | 65mm 입자와 번짐, Extended 프린트. 깨끗한 상업 영상 |
| Ideal 35mm | Neutral 스톡, 35mm 그레인과 중간 세기 할레이션, 위브 없음 |
| Full 35mm | Warm 스톡, 35mm 그레인과 할레이션 전체 세기, 약한 위브와 먼지, Full 프린트 |
| 16mm | Warm 스톡, 16mm 그레인과 번짐, 위브, 먼지 |
| 8mm | Vintage 스톡, 8mm 그레인과 번짐, 아우라, 위브와 브리딩, 많은 먼지 |
| Portra 400 | Kodak Portra 400 스톡, 35mm |
| Vision3 500T | Kodak Vision3 500T 스톡, 약한 위브 |
| Velvia 50 | Fuji Velvia 50 스톡(고채도 슬라이드 느낌) |
| Cinestill 800T | 강한 할레이션(1.3) |
| Tri-X 400 | Kodak Tri-X 400 흑백, 16mm 입자 |
| Eterna 500T | Fuji Eterna 500T, 약한 위브 |
| HP5 Plus 400 | Ilford HP5 Plus 400 흑백, ISO 500 입자 |
| Double-X 5222 | Kodak Double-X 5222 흑백, 16mm 입자, 위브와 브리딩, 먼지 |
| Agfa Vista 200 | Agfa Vista 200, 약한 먼지 |
| Full Frame 35 | 풀프레임 35 포맷(ff35mm)의 곱고 약한 입자와 번짐 |

**오리지널 룩 8개**(17~24번): 필름 스톡을 흉내 내지 않은 룩입니다. **색, 글로우, 그레인, 흠집, 랩, 스플릿 톤, 아큐턴스, 프린트를 모두 직접 지정**하므로 룩끼리 바꿔도 이전 룩의 값이 남지 않습니다. 물리 엔진은 랩(Richness, Vibrance, Split Tone 등)과 Print 그룹을 쓰지 않아서, 이 룩들은 **Physical 컨트롤(노출, 대비, 프린터 라이트, 프리플래시, 블리치 바이패스)로 같은 느낌을 내도록 다시 맞췄습니다**. 룩 기반 엔진에서 랩과 프린트가 만들던 변화를 ColorChecker와 그레이 램프로 재서 맞췄고(평균 오차 ΔE 0.4 ~ 3), 스톡 자체의 모습은 물리 엔진 그대로 둡니다. 맞추는 도구는 `tools/lookfit`에 있습니다. 이 룩들은 Push/Pull을 0으로 둡니다(물리 엔진에서 Push/Pull은 현상 조절이라서). 랩과 스플릿 톤 값은 룩 기반 엔진용으로 그대로 들어 있습니다. 앞의 6개는 개성이 강하고, 마지막 2개는 약한 룩입니다.

| Look | 느낌 |
|---|---|
| Neon Dusk | 밤의 도시. 청록 그림자와 마젠타 하이라이트, 선명한 색, 분홍빛 할레이션과 넓은 블룸 |
| Sun-Faded | 햇빛에 바랜 인화본. 우윳빛 검정, 낮은 대비, 따뜻하고 차분한 색, 16mm 그레인과 약한 먼지 |
| Silver Ash | 거칠고 빠진 색감. 거의 흑백에 가까운 블리치 바이패스, 강한 대비, 굵은 그레인과 흠집 |
| Golden Haze | 몽환적인 골든아워. 따뜻한 빛, 호박색 할레이션과 부드러운 글로우 |
| Cold Steel | 차갑고 깔끔한 룩. 빠진 색, 그림자의 청록빛, 또렷한 대비, 옅은 청백색 글로우 |
| Pastel Pop | 밝고 달콤한 룩. 올라간 노출, 우윳빛 검정, 파스텔 색, 분홍 하이라이트와 민트 그림자 |
| **Clean White** | **화이트 기반의 깔끔한 룩.** 밝고 중립적인 흰색, 부드러운 대비, 그레인과 글로우가 거의 없는 곱고 또렷한 화면 |
| **Mint Pastel** | **약한 초록 톤의 파스텔.** 밝고 가벼운 저대비, 옅은 색, 그림자와 글로우에 살짝 도는 민트빛 |

룩의 값은 제가 정한 근사값이고 실제 필름 데이터가 아닙니다.

## 7. 필름 스톡
Negative > Stock 메뉴(67종):
- **기본 스타일**: Neutral, Warm, Vivid, Vintage, Cross-Process, Bleach Bypass, B&W
- **Kodak**: Portra 160, Portra 400, Portra 800, Ektar 100, Gold 200, Ultramax 400, ColorPlus 200, Vision3 50D, Vision3 250D, Vision3 500T, Ektachrome E100, Tri-X 400, T-Max 100, T-Max 400, Plus-X 125, Double-X 5222, Vision3 200T¹, Kodachrome 64¹, Pro Image 100¹, Gold 100¹, T-Max P3200¹
- **Fuji**: Velvia 50, Provia 100F, Astia 100F, Superia 400, Pro 400H, C200, Eterna 500T, Eterna Vivid, Acros 100, Neopan 400, Pro 160NS¹, Reala 100¹, Velvia 100¹, Eterna 250D¹, Reala Ace¹, Classic Neg¹
- **Agfa**: Vista 200, Vista 400, Optima 200, Precisa CT100, APX 100, APX 400
- **Ilford**: HP5 Plus 400, FP4 Plus 125, Pan F Plus 50, Delta 100, Delta 3200, Delta 400¹, XP2 Super 400¹, Ortho Plus 80¹
- **Cinestill**: 800T, 50D¹, 400D¹
- **그 밖**: Lomography Color 800¹, Lomography Metropolis¹, Harman Phoenix 200¹, Fomapan 400¹, Kentmere 400¹, Rollei Retro 400S¹

¹ 1.2.0에서 추가. 기존 프로젝트의 스톡 선택이 바뀌지 않도록 메뉴 끝(46번부터)에 붙어 있어 메뉴에서는 제조사별로 모여 있지 않습니다.

1.2.0 추가 스톡의 특징:

| 스톡 | 특징 |
|---|---|
| Kodak Vision3 200T | 500T와 같은 텅스텐 영화 필름 계열, 그레인이 더 곱고 할레이션이 약함 |
| Kodak Kodachrome 64 | 높은 대비, 진한 빨강과 따뜻한 톤, 깊은 그림자, 고운 그레인 |
| Kodak Pro Image 100 / Gold 100 | 따뜻한 일상용 컬러 네거티브, 중간 채도 |
| Fuji Pro 160NS | 낮은 대비와 채도, 녹색이 살짝 강한 차가운 톤 |
| Fuji Reala 100 | 자연스러운 색, 약간 차가운 중립 톤 |
| Fuji Velvia 100 | Velvia 50보다 마젠타가 덜한 높은 채도와 대비 |
| Fuji Eterna 250D | 낮은 대비와 채도의 데이라이트 영화 필름 |
| Fuji Reala Ace | 후지 디지털 카메라의 필름 시뮬레이션 REALA ACE를 참고. 단단한 하이라이트와 깊은 그림자, 자연스러운 색이고, 채도가 높은 색일수록 더 눌러 주는 **채도 압축**을 씁니다 |
| Fuji Classic Neg | 후지 필름 시뮬레이션 CLASSIC Neg.를 참고. 오래 묵힌 일반용 네거티브처럼 그림자는 청록·초록, 하이라이트는 마젠타로 갈리고(빨강·파랑 대비를 초록보다 높여 18% 회색 기준으로 갈라짐), 대비가 단단하며 채도는 약간 낮습니다. 채도 압축도 약하게 씁니다 |
| Cinestill 50D / 400D | 렘젯이 없는 영화 필름이라 할레이션이 강함(기본 2배) |
| Lomography Color 800 | 높은 채도, 따뜻한 톤, 굵은 그레인 |
| Lomography Metropolis | 낮은 채도, 높은 대비, 바랜 색 |
| Harman Phoenix 200 | 높은 대비와 주황 기운, 굵은 그레인, 할레이션 방지층이 없어 할레이션이 매우 강함(2.4배) |
| Ilford Delta 400 / Kentmere 400 / Fomapan 400 | 일반 흑백(전정색성) 필름. 대비와 그레인 크기만 다름 |
| Ilford XP2 Super 400 | 컬러 현상(C-41) 흑백, 부드러운 대비와 고운 그레인 |
| Ilford Ortho Plus 80 | 오르토크로매틱: 빨강에 거의 반응하지 않아 빨간 물체와 입술이 어둡게, 하늘은 밝게 나옴 |
| Kodak T-Max P3200 | 고감도 흑백, 굵은 그레인 |
| Rollei Retro 400S | 빨강 감도가 높은 흑백, 피부가 밝고 파란 하늘이 어둡게 나옴 |

- 스톡마다 그레인과 할레이션의 기본 강도가 다릅니다(예: Cinestill 800T는 할레이션이 강하고 Ektar와 Velvia는 그레인이 곱습니다). Grain과 Halation의 Strength는 그 위에 곱해집니다. Halation & Grain Only 모드에서는 스톡이 적용되지 않습니다.
- Look-based 엔진에서는 모든 스톡이 **실제 필름을 측정한 데이터가 아닌 근사값**입니다. Physical density 엔진에서는 제조사 데이터시트를 구할 수 있었던 35개 스톡이 데이터시트의 실측 곡선을 씁니다(16장 "데이터시트 프로파일").

## 8. Source 색공간
Source 메뉴(23종)는 "입력 감마 / 입력 색공간" 형식으로 표시됩니다(메뉴 구분자가 `|`라서 `/`를 씁니다).

| 메뉴 표시 | 감마 | 색공간 |
|---|---|---|
| DaVinci Intermediate / DaVinci Wide Gamut | DaVinci Intermediate | DaVinci Wide Gamut |
| ARRI LogC3 EI800 / ARRI Wide Gamut 3 | ARRI LogC3 EI800 | ARRI Wide Gamut 3 |
| ARRI LogC4 / ARRI Wide Gamut 4 | ARRI LogC4 | ARRI Wide Gamut 4 |
| Sony S-Log3 / S-Gamut3.Cine | Sony S-Log3 | S-Gamut3.Cine |
| RED Log3G10 / REDWideGamut | RED Log3G10 | REDWideGamut |
| ACEScct / ACES AP1 | ACEScct | ACES AP1 |
| Rec.709 Gamma 2.4 / Rec.709 | Rec.709 Gamma 2.4 | Rec.709 |
| Panasonic V-Log / V-Gamut | Panasonic V-Log | V-Gamut |
| Canon Log 2 / Cinema Gamut | Canon Log 2 | Cinema Gamut |
| Canon Log 3 / Cinema Gamut | Canon Log 3 | Cinema Gamut |
| Fujifilm F-Log / Rec.2020 | Fujifilm F-Log | Rec.2020 |
| Fujifilm F-Log2 / Rec.2020 | Fujifilm F-Log2 | Rec.2020 |
| Apple Log / Rec.2020 | Apple Log | Rec.2020 |
| BMDFilm Gen 5 / BMD Wide Gamut | BMDFilm Gen 5 | BMD Wide Gamut |
| Sony S-Log3 / S-Gamut3 | Sony S-Log3 | S-Gamut3 |
| Linear / Rec.709 | Linear | Rec.709 |
| Linear / ACES AP1 (ACEScg) | Linear | ACES AP1 (ACEScg) |
| sRGB Gamma / Rec.709 | sRGB Gamma | Rec.709 |
| Sony S-Log2 / S-Gamut | Sony S-Log2 | S-Gamut |
| Nikon N-Log / Rec.2020 | Nikon N-Log | Rec.2020 |
| DJI D-Log / D-Gamut | DJI D-Log | D-Gamut |
| Leica L-Log / Rec.2020 | Leica L-Log | Rec.2020 |
| Canon Log / Cinema Gamut | Canon Log(1세대) | Cinema Gamut |

- F-Log와 F-Log2, Apple Log는 Rec.2020 원색을 씁니다. S-Log3 / S-Gamut3는 S-Gamut3.Cine 대신 S-Gamut3 원색을 씁니다.
- 커브 상수는 제조사 규격(공개 구현과 대조)을 따랐고, 18% 회색의 코드값이 공개된 값과 일치하는지 자동 테스트로 확인했습니다(예: V-Log 0.4233, F-Log 0.4593, Apple Log 0.4883). Canon Log는 90% 흰색을 1.0으로 정의하므로 내부에서 0.9배 보정합니다. 코드값은 비디오 레벨이 아닌 0~1 풀 레인지(Resolve 내부 값) 기준입니다.
- 1.1.1에서 추가한 다섯 프로파일은 저장된 프로젝트의 메뉴 번호를 지키려고 메뉴 끝에 붙였습니다. 18% 회색 코드값: S-Log2 0.3395(347), N-Log 0.3637(372), D-Log 0.3988(408), L-Log 0.4353(445), Canon Log 0.3434(351). L-Log는 Leica 규격 자체가 선형/로그 경계(코드 약 0.138)에서 10비트 코드 1단계 미만만큼 끊겨 있으며 그대로 따랐습니다. Leica SL(Typ 601)은 L-Log 색공간이 Rec.2020이 아니므로 색이 조금 다를 수 있습니다.
- **Canon Log 2/3 수정(1.1.1)**: 이전 버전은 Canon 커브에서 비디오 레인지 변환이 빠져 18% 회색을 C-Log2 0.392, C-Log3 0.328로 읽었습니다. Canon 규격(v1.2 상수) 값인 0.398(407), 0.343(351)로 고쳤으므로 이전 버전은 같은 영상을 C-Log2에서 약 0.08스톱, C-Log3에서 약 0.16스톱 밝게 읽었으므로, 이 소스를 쓰던 노드는 그만큼 어두워집니다(맞는 노출로 돌아옵니다).
- **아직 없는 프로파일**: DJI D-Log M, D-Log2, Blackmagic Film Gen4/4.6K, GoPro Protune, Z CAM Z-Log2(공개 규격 상수를 확인하지 못해 넣지 않았습니다).
- 소스에 맞지 않는 Source를 고르면 색과 밝기가 틀어지고, 할레이션과 그레인의 세기도 달라집니다. 특히 할레이션은 장면의 밝기(스톱)를 기준으로 광원을 정하므로 **Source가 틀리면 할레이션이 거의 안 보이거나 너무 강해질 수 있습니다.**

## 9. 필름 포맷과 LUT 제너레이터
### 필름 포맷(Style 메뉴)
Halation Style, Grain Gauge, Bloom Gauge, Damage Gauge는 같은 다섯 포맷을 씁니다. 메뉴는 크기 순서(s8mm, s16mm, s35mm, ff35mm, 65mm)입니다. ff35mm을 65mm 앞으로 옮기면서 저장된 값의 번호가 바뀌었으므로, 그 전에 저장한 프로젝트에서 65mm와 ff35mm를 고른 노드는 두 포맷이 서로 바뀌어 보입니다(Look을 다시 적용하면 맞춰집니다). 메뉴의 `s`는 Super를 뜻합니다(s35mm = Super 35).

| 포맷 | 설명 |
|---|---|
| s8mm | 가장 작은 포맷. 입자가 크고 번짐과 흠집이 큼 |
| s16mm | 입자와 번짐이 큼 |
| s35mm (Super 35) | 기본 |
| ff35mm | **풀프레임 35**(36 x 24 mm, Super 35보다 가로 약 1.45배). Super 35와 65mm 사이 |
| 65mm | 가장 큰 포맷. 곱고 약함 |

포맷이 클수록 화면 대비 입자와 번짐이 작고 약합니다. 값은 근사값입니다.

### LUT 제너레이터(맨 아래 그룹)
지금 설정의 **색 처리 부분을 3D LUT(.cube)로 구워** 다른 프로그램이나 다른 노드에서 같은 색감을 쓸 수 있게 합니다.
1. `LUT Size`를 고릅니다(17 빠름, 33 표준, 65 정밀).
2. `Save To`에 저장할 파일 경로를 적습니다. 비워 두면 Documents 폴더(없으면 홈 폴더)에 `CoGemPro_<룩 이름>_<크기>.cube`로 저장합니다. 호스트에 따라 찾아보기 버튼이 없을 수 있어서, 그때는 경로를 직접 붙여 넣습니다.
3. `Generate LUT`를 누르면 저장하고, `Result` 칸에 저장된 위치(또는 오류)를 보여 줍니다.

- **들어가는 것**: Camera(노출, 색온도, 틴트), Negative(스톡), Lab(색, 대비, 스플릿 톤, 푸시/풀, 프린터 라이트), Print, Display. 입력은 선택한 Source 공간의 값(0~1), 출력은 선택한 Display의 값(0~1)입니다.
- **들어가지 않는 것**: 할레이션, 아우라, 블룸, 그레인, 먼지, 머리카락, 스크래치, 게이트 위브, 필름 브리딩, 아큐턴스. 주변 픽셀이나 프레임 번호에 따라 달라서 LUT로 만들 수 없습니다. 이런 효과는 플러그인으로 계속 적용해야 합니다.
- 키프레임이 있는 값은 **현재 프레임의 값**으로 구워집니다.
- 정확도: 실제 프레임에서 플러그인의 색 처리와 비교하면 33 크기는 평균 오차가 8비트 한 단계(0.0039)보다 작습니다. 색이 크게 바뀌는 룩에서는 가장 큰 오차가 한두 단계까지 생길 수 있어 그럴 때는 65를 쓰세요.
- 결과는 .cube를 읽는 프로그램(Resolve, Premiere 등)에서 쓸 수 있습니다. 이 플러그인에서 만든 LUT를 이 플러그인 위에 다시 얹으면 색 처리가 두 번 적용됩니다.

## 10. GPU 가속과 문제 해결
**두 가지 경로**가 있고, 둘 다 실패하면 자동으로 CPU로 전환됩니다.
1. **Resolve의 GPU 프레임을 그대로 사용(복사 없음, 4K 이상에서 가장 빠름)**: Resolve가 GPU 처리 모드일 때 플러그인이 Resolve가 준 CUDA / OpenCL / Metal 프레임과 스트림 또는 커맨드 큐를 그대로 써서 처리합니다. **Use GPU**를 끄거나 자체 테스트가 실패하면 프레임을 GPU에서 받아 CPU 엔진으로 처리한 뒤 돌려줍니다(렌더가 실패하지 않음).
2. **자체 장치 사용(CPU 프레임을 복사해서 처리)**: Resolve가 GPU 프레임을 주지 않을 때의 경로입니다. Windows/Linux는 CUDA를 먼저 시도하고 안 되면 OpenCL, macOS는 Metal을 먼저 시도하고 안 되면 OpenCL을 씁니다.

파라미터 **Use GPU**를 끄면 두 경로 모두 CPU 엔진으로 처리합니다(1.0.0 리뷰에서 이 체크박스와 Output 메뉴가 실제로는 읽히지 않던 문제를 고쳤습니다).

- 드라이버(`nvcuda`, `OpenCL`)와 시스템 Metal 프레임워크는 실행 시점에 찾습니다. 커널은 하나(`src/gpu/film_kernels.cl`)이고, Metal(MSL)로는 실행 시점에 자동 변환합니다. CUDA용은 빌드할 때 미리 변환해 PTX로 컴파일해 둡니다(13장).
- **CUDA는 NVIDIA 드라이버만 있으면 됩니다.** 커널은 빌드할 때 PTX(compute_52, GTX 900 시리즈 이후 모든 NVIDIA GPU)로 미리 컴파일되어 플러그인에 들어 있고, 드라이버가 처음 실행할 때 설치된 GPU에 맞게 변환합니다. 특정 GPU용 설정은 없습니다. 공식 빌드는 CUDA 12.0으로 만들므로 드라이버 527.41(Windows) / 525.60(Linux) 이상이 필요합니다. 드라이버가 더 오래되어 PTX를 읽지 못하면 CUDA Toolkit의 NVRTC가 있을 때 실행 시점에 컴파일하고, 그것도 없으면 OpenCL(자체 장치 경로) 또는 CPU 엔진(Resolve GPU 프레임 경로)으로 처리합니다. 로그에 `Using the precompiled CUDA kernels`가 있으면 미리 컴파일된 커널로 동작 중입니다.
- **자체 테스트**: 각 백엔드는 처음 쓰기 전에 **세 장**을 GPU와 CPU로 각각 렌더링해 비교하고, 하나라도 어긋나면 그 백엔드를 쓰지 않고 CPU로 처리합니다. 작은 이미지(96x54), Camcorder 모드(160x90), 그리고 960x540 프레임으로 줄을 여러 구간으로 나눈 블러, 해상도를 낮춰 하는 블러(할레이션 최대 반경, 블룸, 아우라, 아큐턴스), 그레인 Size 경로를 모두 켠 것입니다.
- **로그**: `%TEMP%\CoGemPro_gpu.log`(Windows) 또는 `/tmp/CoGemPro_gpu.log`(Linux/macOS). 어떤 백엔드가 선택됐는지, 자체 테스트의 `Self-test (...)` 줄과 `FAILED` 여부, 실패 원인이 적힙니다.
- **환경변수**: `OPENFILM_GPU_BACKEND=cuda|opencl|metal|cpu`(백엔드 강제, 진단용), `OPENFILM_DISABLE_HOST_GPU=1`(Resolve GPU 프레임 경로 끄기), `OPENFILM_THREADS=N`(CPU 스레드 수, 기본은 전체 코어).

**화면에 가로줄이나 이상한 무늬가 생길 때**
1. 그 노드에서 **Use GPU**를 끄거나 `OPENFILM_GPU_BACKEND=cpu`를 설정하고 다시 열어 봅니다. 사라지면 GPU 경로의 문제입니다.
2. 로그에서 `Self-test (large, all blur paths ...)` 줄과 `FAILED` 여부, GPU 종류를 확인합니다.
3. 그래도 계속되면 GPU 종류, OS, Resolve 버전, 그 프레임에서 켜 둔 효과를 알려 주세요.
- 4K급 프레임에서 배경과 밝은 면에 구간별로 끊긴 가로줄이 보고된 적이 있고, 이 PC의 에뮬레이션과 CPU 경로에서는 재현되지 않아 **원인을 특정하지 못했습니다.** 위 자체 테스트는 이런 손상을 막기 위해 강화한 것입니다.

## 11. 팁과 알려진 한계
- **키프레임**: Look 메뉴는 키프레임 대상이 아니고, 메뉴를 실제로 바꿀 때만 값을 적용합니다. 호스트가 같은 값을 다시 보내거나 키프레임을 찍어도 설정을 덮어쓰지 않습니다.
- **재현성**: 게이트 위브, 필름 브리딩, 그레인, 흠집은 프레임 번호 기반이라 같은 프레임은 항상 같은 결과입니다. 클립별 시작점은 클립의 프레임 범위로 정합니다(Automatic Time Offset).
- **Radius 슬라이더(Halation)**: 내부 블러가 정수 반지름이라 작은 해상도에서는 값이 단계적으로 움직일 수 있습니다. 그레인의 Size와 Softness는 연속으로 움직입니다.
- **그레인 Size/Softness**: 입자는 1픽셀보다 작아질 수 없습니다. HD의 기본 35mm 그레인은 이미 1픽셀 수준이라 Size를 1.0 아래로 내려도 변화가 거의 없고, Softness를 기본값 아래로 내리면 더 가늘어지는 대신 가장자리가 또렷한 거친 입자가 됩니다.
- **CPU 경로**는 느립니다(해상도와 코어 수에 따라 다름). 실시간 재생은 GPU 경로를 권장하고, CPU는 캐시나 렌더용으로 생각하세요. 4K는 메모리를 많이 씁니다.
- **출력 인코딩**은 Display 설정 그대로이므로 타임라인의 출력 색공간과 맞추세요.
- **구현하지 않은 것**: 전체 스톡의 실측 라이브러리(스톡 67종 중 Physical density 엔진에서 제조사 데이터시트 곡선을 쓰는 것은 35종, 나머지는 근사 프리셋), Photo Mode, ACES / DaVinci Color Management(RCM) 전용 디스플레이 옵션, 100개 이상의 Looks 라이브러리(대신 23개 룩). Lab의 알고리즘 등 설명서에 수식이 없는 부분은 **제가 해석해서 새로 만든 것**입니다.

## 12. 저장된 프로젝트와 호환성
- **1.4.0 변경**: Camcorder 그룹이 Print 아래로 옮겨졌고(저장된 설정에는 영향 없음), 먼지, 머리카락, 스크래치의 양이 이전의 절반이 되었습니다. 이전 프로젝트에서 같은 설정이라도 흠집이 절반만 나옵니다.
- **Grain Model(다음 버전)**: 기본값이 Density입니다. 이전 버전에서 저장한 Physical density 프로젝트는 호스트가 이 파라미터를 저장하지 않았으므로 Density 그레인으로 열립니다. 이전 그레인이 필요하면 Exposure를 고르면 됩니다.
- 파라미터 ID와 메뉴 항목 순서는 바꾸지 않고, 새 항목은 메뉴 맨 뒤에 추가하는 방식으로 만들었습니다. 그래서 이전 버전에서 저장한 프로젝트의 설정이 유지됩니다.
- Halation과 Grain 메뉴를 재구성하면서 다음 이전 파라미터는 **숨겨진 채로 남아 있습니다**: Halation Sharpness(이전 범위 0~1), Grain의 Shadows / Midtones / Highlights / Softness / Saturation(이전 범위), Gauge / ISO / Dust 메뉴. Grain Style과 Dust Enabled / Style 메뉴가 이 값들을 대신 써 줍니다.
- 이전에 저장한 프로젝트에서 **Halation Sharpness와 Grain의 Shadows / Midtones / Highlights / Softness / Saturation에 바꿔 둔 값은 새 슬라이더로 옮겨지지 않고 기본값으로 돌아갑니다.** 이전에 정한 Gauge, ISO, Dust 단계는 그대로 적용되고, 프로젝트를 열 때 화면의 Style, Gauge, Dust Enabled / Style 메뉴도 그 값으로 맞춰집니다.
- 새 슬라이더가 이전 값과 대응하는 방식: Shadows와 Midtones = 입자량 x (1 + 값), Highlights = 입자량 x 값, Softness와 Saturation과 Sharpness = 이전 기본값에서 +-0.5 x 값. 그래서 기본값으로 만든 결과는 이전과 같습니다.

## 13. 개발자용: 빌드, 테스트, 서명
**빌드**
1. OpenFX SDK: `git clone https://github.com/AcademySoftwareFoundation/openfx`
2. `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DOFX_SDK_DIR=/경로/openfx`
3. `cmake --build build --config Release` → `build/CoGemPro.ofx.bundle`
4. **CUDA 커널 미리 컴파일(Windows/Linux)**: 빌드 PC에 CUDA Toolkit의 NVRTC(`nvrtc64_*.dll` / `libnvrtc.so`)가 있으면 설정 단계에서 `tools/gen_ptx.cpp`가 커널을 CUDA로 변환하고 NVRTC로 PTX를 만들어 플러그인에 넣습니다. nvcc가 아니라 NVRTC를 쓰므로 호스트 컴파일러가 관여하지 않아 Visual Studio 버전(2026 포함)과 무관합니다(nvcc 12.0은 MSVC 14.5x의 STL 헤더에서 `STL1002`로 실패했음). 아키텍처는 그 NVRTC가 지원하는 가장 낮은 것(CUDA 12.x는 compute_52, 13.x는 compute_75)이며 `-DOPENFILM_PTX_ARCH=`로 바꿀 수 있습니다. NVRTC를 못 찾거나 실패하면 경고만 내고 PTX 없이 빌드합니다(이때 CUDA는 실행 PC에 NVRTC가 있어야 함). 배포용 빌드는 `-DOPENFILM_REQUIRE_CUDA_PTX=ON`으로 PTX가 없으면 실패하게 합니다(GitHub Actions는 `pip install nvidia-cuda-nvrtc-cu12==12.0.140`으로 받은 NVRTC를 `CUDA_PATH`로 지정해 이렇게 빌드). CUDA_PATH 환경변수나 `/usr/local/cuda`에서 툴킷을 찾습니다.
5. Resolve의 GPU 프레임 경로는 CMake 옵션 `OPENFILM_HOST_GPU`(기본 켜짐)로 빌드됩니다. 이 부분이 빌드되지 않으면 `-DOPENFILM_HOST_GPU=OFF`로 끄면 자체 장치 경로만 남습니다.

**설치 프로그램**: Windows는 Inno Setup 설치 후 `iscc installer\windows\CoGemPro.iss`, macOS는 `./installer/macos/build_pkg.sh`(배포용은 Developer ID 서명과 공증 필요), Linux는 `./installer/linux/build_deb.sh`. 세 OS를 한 번에: 이 폴더를 GitHub에 올리면 `.github/workflows/build.yml`이 각 OS에서 빌드와 테스트를 하고 설치 프로그램을 Artifacts로 올립니다. 코드 서명은 `docs/SIGNING.md`를 보세요.

**테스트**(저장소 폴더에서 실행, OpenFX 불필요)
```
g++ -std=c++14 -O2 -Wall -Wextra -pthread tests/test_engine.cpp -o t && ./t
g++ -std=c++14 -O2 -Wall -Wextra -pthread tests/test_gpu.cpp -o tg -ldl && ./tg
bash tests/run_dialect_tests.sh
bash tests/run_cuda_mock_tests.sh     # Linux: CUDA 대체 경로(가짜 드라이버)
```
엔진 테스트는 색 처리 항등성, 스레드 간 결과 일치, 로그 커브, 그레인(크기, 부드러움, 프레임 간 상관), 할레이션 모양, 메뉴 구성, 룩, LUT, Physical Film Engine의 농도 단조성과 전체 렌더 경로, 버전 일치 등을 확인합니다. GPU 테스트는 GPU 없이 커널을 CPU에서 실행해 엔진 결과와 비교하고, 변환 테스트는 CUDA와 Metal 변환본으로 같은 일을 합니다(Windows CI에서는 둘 다 건너뜁니다). CUDA 대체 경로 테스트는 가짜 드라이버와 NVRTC로 아키텍처 폴백, NVRTC가 없을 때의 CPU 처리, 리소스 해제를 확인합니다.

**속도 측정**: `g++ -std=c++14 -O2 -pthread tests/bench_engine.cpp -o bench && ./bench 3840 2160` 은 대표 설정 9가지(두 엔진, 데이터시트 스톡, 흑백, 그레인 모델, 프린트 출력)의 CPU 프레임 시간과 출력 해시를 보여 줍니다. 최적화 전후로 해시가 같으면 결과가 비트 단위로 같습니다(`OPENFILM_THREADS=1`이면 시간이 더 안정적입니다).

**작업 규칙**: CPU 엔진과 GPU 커널은 항상 같은 수식으로 유지하고, 바꾼 뒤에는 위 세 테스트를 모두 실행합니다. 버전은 `src/Version.h`가 기준이고 `CMakeLists.txt`, `resources/Info.plist`, 설치 프로그램 스크립트와 일치해야 합니다(테스트가 확인).

**필름 데이터 다시 만들기(1.4.0)**: `src/FilmProfiles.h`는 손으로 고치지 않고 `tools/filmdata/`에서 만듭니다. 데이터시트 PDF(주소는 `tools/filmdata/sources.py`)를 한 폴더에 받은 뒤 `pip install pymupdf colour-science scipy pillow` → `python3 -I tools/filmdata/extract.py <PDF 폴더>`(곡선 추출, `tools/filmdata/data/*.json`) → `python3 -I tools/filmdata/gen.py`(행렬 계산과 헤더 생성). 새 스톡은 `sources.py`에 차트 위치를, `stocks.py`에 스톡 이름과 광원을 넣습니다.

**주요 폴더**: `src/FilmEngine.h`(필름 엔진), `src/PhysicalFilm.h`와 `src/FilmProfiles.h`(물리 엔진과 데이터시트 테이블), `src/ParamTable.h`(파라미터, 그룹, 룩), `src/ParamRead.h`(값 읽기와 이전 값 대응), `src/CoGemPro.cpp`(OpenFX 연결), `src/LutExport.h`(LUT), `src/GpuEngine.h`와 `src/gpu/`(GPU), `tools/filmdata/`(데이터시트 디지털화), `tests/`, `installer/`, `docs/`.

## 14. 변경 내역
### 다음 버전
- **전체 코드 리뷰 수정(오류 3건)**: 무작위 파라미터 퍼징(CPU와 GPU 에뮬레이션 비교, ASan / UBSan), LUT와 단일 픽셀 비교, 회색 램프 단조성 검사로 찾았습니다.
  - GPU: Look-based 엔진에서 Print > System이 Kodak 2383 / 3513DI / Endura일 때, 숨은(비활성) Physical Print Contrast 값을 GPU만 적용해 CPU와 결과가 달랐습니다(Physical에서 Look-based로 바꾼 뒤 Print Contrast가 1이 아닌 경우). 이제 두 엔진 모두 Look-based 인쇄에서는 이 값을 쓰지 않습니다.
  - LUT Generator: Physical density 엔진(기본값)에서 Film Sharpness(MTF)와 층간 확산이 LUT의 이웃 칸을 서로 번지게 해 LUT가 크게 틀어졌습니다(시험에서 최대 0.68). 이제 LUT에서는 두 항목을 끄고 색만 굽습니다.
  - Physical > Print / Scan = Cineon Film Log: 리버설(슬라이드) 스톡(Velvia 50 / 100, Provia 100F, Ektachrome E100)은 노출이 늘수록 코드값이 줄어 영상이 거꾸로 나왔습니다. 이제 다른 스톡처럼 노출에 따라 오릅니다(CPU와 GPU 모두).
- **Grain 메뉴 재구성**: Grain 그룹을 Enabled, Style, Gauge, Strength, Size, Saturation으로 줄이고, 나머지를 하위 그룹으로 나눴습니다. 하위 그룹은 Spatial Characteristics(Softness, Roughness, Streaks, Desqueeze), Tonal Distribution(Style, Shadows, Midtones, Highlights), Channel Mix(Red, Green, Blue), Granule Brightness(Bright Granules, Dark Granules), Dust(Enabled, Style, Strength, Dark Dust Mix), Film Damage(Hair, Scratches, Damage Gauge), Advanced(Grain Model, Automatic Time Offset, Time Offset)입니다. More Grain 그룹은 없어졌습니다. 저장 프로젝트 호환성은 고려하지 않았습니다(이전 프로젝트는 새 기본값으로 열립니다).
  - 새 항목: **Roughness**(거친 장과 고운 장의 섞임을 옮겨 질감만 바꿈), **Dark Granules**(Granule Bright를 밝은 쪽과 어두운 쪽 둘로 나눔), Tonal Distribution **Style**(Simple / Smooth), **Dark Dust Mix**(어두운 먼지 비율). 새 항목은 모두 CPU와 GPU에서 같은 식입니다.
  - 값의 의미가 바뀐 항목: Saturation 0 ~ 2(기본 1), Highlights 기본 0(= 엔진의 0.8배), Channel Mix 0 ~ 3, Dust Strength 0 ~ 2(먼지에만 적용, 머리카락·스크래치는 Film Damage에서 항상 진하기 1), Bright / Dark Granules는 각각 한쪽만 (1 + 값)배.
- **저조도 톤과 색 수정(Kodak 2383 프린트)**: 어두운 영상에서 Physical density 결과가 들뜨고 붉던 문제를 고쳤습니다.
  - 2383 표시 모델: 디지타이즈한 염료 곡선을 END 정의(세 염료 1.0 = 시각 농도 1.0의 무채색)에 맞게 정규화했습니다. 전에는 프린트 농도가 전체적으로 약 13% 낮게 계산되어 검정이 떠 있었습니다(Vision3 500T 검정 코드 0.055 → 0.037, 중간톤 대비 상승).
  - 무채색 그레이 스케일: Status M 곡선을 프린팅 농도로 그대로 쓰면서 생기던 채널 크로스오버(그림자가 붉고 하이라이트가 시안·그린)를 없앴습니다. 2383에서 컬러 네거티브의 빨강·파랑 프린팅 농도를 그레이 스케일이 무채색으로 인화되도록 스톡마다 맞췄습니다(추정값, 초록은 차트 그대로). 500T 그림자의 R/G 차이 +50% → ±10% 이내. Fujifilm 3513DI, Endura는 아래 항목에서 고쳤습니다.
  - Status A 차트(Fujifilm 3513DI, Kodak Endura, 리버설 스톡 Velvia·Provia·Ektachrome)의 검정 색: Status A 농도를 염료 양으로 그대로(피크 정규화) 쓰면서 검정이 크게 물들어 있었습니다(500T → 3513DI 검정 R이 G의 6.8배, Endura 보라색, Velvia 50 붉은 검정 R 9.8배). 염료를 END와 같은 기준(1.0 = 시각 농도 1.0 무채색)으로 맞추고, 각 층이 D-max에 있을 때의 최대 검정이 무채색이 되도록 빨강·파랑 염료 양을 맞췄습니다(추정). 그 위에 2383과 같은 그레이 스케일 맞춤을 적용했습니다. 남은 것: 3513DI는 파랑 곡선의 대비가 높아 −3 ~ −1스톱이 약간 파랗고(최대 +38%), Velvia 50은 하이라이트가 약간 붉습니다(+20%).
  - Look-based + Print System = Kodak 2383: 기준 네거티브가 회색 아래 2.9스톱에서 잘려 그보다 어두운 부분이 모두 같은 검정으로 나오던 문제를 고쳤습니다(토우 추가, 회색 위는 그대로). 같은 방식으로 그레이 스케일도 무채색으로 맞췄습니다.
- **노출 계산을 루트 다항식으로(Physical density, 데이터시트 스톡)**: 장면의 색이 네거티브 각 감광층의 노광으로 바뀌는 식을 3×3 행렬에서 루트 다항식(행렬에 √(RG), √(GB), √(RB) 항을 더한 식)으로 바꿨습니다. 메뉴는 없고 이 방식으로만 작동합니다. 실제 반사율 68개(ColorChecker, CIE 13.3 / CIE 224 시험색, NIST CQS)를 데이터시트 분광 감도로 적분한 층 노광에 맞췄고, 맞출 때 뺀 세트로 검증한 평균 오차가 35개 스톡 평균 0.093스톱에서 0.059스톱으로 줄었습니다. 무채색은 그대로이고 렌더 속도도 같습니다. 층간 효과(인터이미지) 세기도 새 노광으로 다시 맞췄습니다(대부분 5~10% 낮아짐, 데이터시트 없는 스톡의 DIR Couplers 기준값 2.58 → 2.37).
  - 함께 시험한 방식: 픽셀마다 매끈한 스펙트럼(파장 2차식의 시그모이드)을 뉴턴법으로 풀어 분광 감도와 적분하는 스펙트럼 업샘플링은 평균 오차 0.167스톱으로 행렬보다 부정확했고 CPU가 약 1.8배 느려서 넣지 않았습니다. 매끈한 스펙트럼은 눈이 거의 못 보는 짧은·긴 파장(필름 청색·적색층이 보는 곳)을 실제 물체와 다르게 채웁니다.

### 1.5.0
- **렌더 최적화(결과 동일)**: 그림은 바꾸지 않고 계산만 줄였습니다. CPU 벤치(`tests/bench_engine.cpp`, 9가지 설정)의 출력 해시가 최적화 전 main과 비트 단위로 같고(1920×1080, 1001×577, 64×37, 스레드 1개와 4개), GPU 에뮬레이션 비교 결과도 그대로입니다. 한 스레드 960×540 기준으로 프레임 시간이 3~11 % 줄었고 흑백 스톡(Physical density)은 약 26 % 줄었습니다.
  - 세로 박스 블러의 소수 반지름 경로(그레인, 필름 MTF, 층간 확산)를 컴파일러가 벡터화할 수 있는 형태로 바꿨습니다.
  - Look-based 엔진에서 Print가 Cinema / Telecine일 때 그레인 평균 보정 표(약 10 ms)를 프레임마다 한 스레드로 다시 만들던 것을, 설정이 바뀔 때만 여러 스레드로 만들고 CPU와 GPU가 같이 씁니다.
  - 데이터시트 감광곡선(네거티브, 프린트)의 보간 기울기를 픽셀마다 나눗셈으로 구하던 것을 한 번만 계산해 둡니다.
  - 흑백 스톡의 Density 그레인은 세 채널이 같은 값이라 한 번만 계산합니다(CPU, GPU).
  - GPU: 연달아 실행되던 배율·더하기 커널(필름 MTF 산란 합성, 그레인 가장자리 강조, 블룸, 캠코더 디테일)을 한 커널 `k_mix`로 합쳐 평면 전체를 읽고 쓰는 횟수를 줄였습니다.
  - 정리: 쓰이지 않던 함수와 중복 계산(빈 `setKernelSourceIfNeeded`, `gaussBlurF` 래퍼, 같은 네거티브 설정 두 번 계산 등)을 없앴습니다.
- **농도 의존 층간 효과(인터이미지)**: Physical density 엔진의 층간 효과가 노출 위치와 상관없는 한 값(로그 노광을 평균에서 벌림) 대신, 실제 DIR 커플러처럼 **각 층이 현상된 만큼 다른 두 층을 억제**합니다. 그래서 채도 보정이 중간톤에서 가장 크고 암부(토)와 하이라이트(숄더)에서는 약하며, 억제제가 필름 위에서 퍼지므로(기본 25µm) 넓은 색 면은 보정을 다 받고 아주 가는 색 디테일은 덜 받습니다. 무채색은 그대로라 회색 계단은 데이터시트 곡선과 같습니다(테스트로 확인). 세기는 스톡마다 이전과 같은 기준(ColorChecker 평균 채도를 분광 겹침이 없을 때만큼)으로 다시 맞췄고, 데이터시트에 층간 값이 없어 추정이며 층 사이 억제 비율은 같다고 두었습니다. **DIR Couplers**는 이제 스톡 고유 값에 더하는 양(1에서 두 배)이고, **DIR Diffusion**은 필름 위 µm 단위(기본 25, 0~150, 화면 크기는 Grain Gauge를 따름)입니다. 이전 DIR의 같은 층 억제(무채색 경계의 국부 대비)는 Film Sharpness의 인접 효과가 데이터시트 값으로 맡으므로 뺐습니다. MTF 맞춤도 새 층간 효과를 거쳐 다시 했습니다. CPU와 GPU는 같은 식이며 GPU 에뮬레이션, CUDA / Metal 변환 테스트로 확인했습니다. 실제 GPU와 Resolve에서는 아직 확인하지 않았습니다.
- **필름 선예도(Physical Film Engine > Film Sharpness (MTF))**: 각 스톡 데이터시트의 MTF 차트(16장)를 읽어 층별 광산란과 현상 인접 효과로 재현합니다. 기본값 Datasheet, 크기는 Grain Gauge를 따릅니다(Physical Film Engine의 "필름 선예도" 절). 엔진 렌더의 응답이 차트 맞춤 모델과 0.035 이내로 일치함을 테스트로 확인했습니다. CPU와 GPU는 같은 식이며 GPU 에뮬레이션, CUDA / Metal 변환 테스트로 확인했습니다. 실제 GPU와 Resolve에서는 아직 확인하지 않았습니다.
- **CPU 블러 정밀도**: 박스 블러의 누적 합이 아주 밝은 픽셀(예: 65504)을 지난 뒤 같은 줄의 어두운 값의 자릿수를 잃던 문제를 고쳤습니다(GPU는 이미 보정 합산을 씀).
- **밀도 도메인 그레인(Grain > Grain Model)**: Physical density 엔진에 그레인을 현상된 네거티브의 농도에 넣는 **Density** 모델을 추가했습니다. 컬러 필름과 XP2 Super는 노출과다에서 곱고 노출부족에서 거칠어지며, 일반 흑백 필름은 노출과다에서 거칠어집니다(Grain 절 설명). 기본값은 Density이며, 이전 방식은 Exposure로 고를 수 있습니다. 이전 프로젝트도 Density로 열립니다. CPU와 GPU는 같은 식이며 GPU 에뮬레이션, CUDA / Metal 변환 테스트로 확인했습니다. 실제 GPU와 Resolve에서는 아직 확인하지 않았습니다.
- **모든 Look에서 Weave, Breath, Dust, Hair, Scratches를 끔**: Look을 고르면 이 다섯 효과가 Off로 설정됩니다(Vision3 500T 기본 룩 포함; 전에는 Full 35mm, 16mm, 8mm, Vision3 500T, Trix, HP5, Double-X, Vista, Sun-Faded, Silver Ash 등이 켜 두었습니다). 컨트롤은 그대로 있어 필요하면 직접 켭니다. 저장된 프로젝트의 값은 바뀌지 않고, Look 메뉴를 다시 고를 때부터 적용됩니다.
- **기본 룩을 Vision3 500T로**: 새로 넣은 플러그인이 Look 메뉴에서 Vision3 500T를 고른 것과 같은 상태로 시작합니다(Stock Kodak Vision3 500T, Physical density). 파라미터 기본값(Look Custom, Stock Neutral 등)은 바꾸지 않았습니다. 호스트가 기본값과 같은 값을 프로젝트에 저장하지 않으면 기본값을 바꾸는 순간 이전 프로젝트의 그림이 바뀔 수 있기 때문입니다. 대신 인스턴스가 만들어질 때 모든 값이 기본값이면(키프레임 없음) 새로 넣은 것으로 보고 룩을 적용합니다. 값을 하나라도 바꾼 이전 프로젝트는 그대로 열리고, 아무것도 바꾸지 않고 저장한 이전 인스턴스만 Vision3 500T로 열립니다. Resolve에서 효과를 초기화(Reset)하면 파라미터 기본값(Custom, Neutral)으로 돌아갑니다.
- **출력 옵션 추가(Print > System, Physical density > Print / Scan)**: 두 엔진 모두에 **Linear**(장면 기준 선형), **Cineon Film Log**(Kodak Cineon 로그 코드값), **Fujifilm Eterna-CP 3513DI** 프린트 필름, **Kodak Endura Premier** 인화지를 추가했고, Look-based 엔진에는 **Kodak 2383**도 넣었습니다. 새로 넣은 플러그인은 두 메뉴 모두 Kodak 2383으로 시작합니다(Print > System 기본값 Cinema → Kodak 2383; 룩은 지금처럼 System을 Cinema로 둠). 기존 항목은 번호와 결과가 그대로이고(main과 비트 단위로 같음 확인) 새 항목은 메뉴 끝에 붙어 저장된 프로젝트는 바뀌지 않습니다. 3513DI는 Fujifilm 영화 필름 매뉴얼의 특성곡선(Status A)을 쓰고, 매뉴얼에 분광 감도와 염료 농도가 없어 2383의 것을 빌렸습니다(추정). Endura는 Kodak E-4070의 특성곡선, 분광 감도, 염료 농도를 모두 썼고 D50 관찰 광원 기준으로 화면에 맞췄습니다. 두 PDF는 사용자가 제공했습니다. Look-based 엔진의 프린트 필름 출력은 그 엔진의 선형 이미지를 기준 네거티브(감마 0.87)로 보고 인화합니다. Linear / Cineon / 스캔에서는 Print Contrast, Preflash, Print Bleach Bypass가, Cineon에서는 Output 메뉴가 비활성화됩니다.
- **코드 리뷰 수정**:
  - **NaN / 무한대 입력**: 앞 노드나 손상된 파일에서 NaN 픽셀이 들어오면 Physical density 엔진이 감광곡선 표 밖을 읽어 플러그인(과 Resolve)이 멈출 수 있었습니다. 또 NaN이나 무한대 픽셀 하나가 할레이션, 블룸, 그레인, 아큐턴스 블러의 누적합을 타고 그 줄의 나머지 구간을 NaN(검거나 흰 가로줄)으로 만들었습니다. 이제 디코드 직후 NaN은 0, 무한대와 ±65504를 넘는 값은 ±65504로 바꿉니다(CPU와 GPU 같은 식). 정상 프레임의 결과는 바뀌지 않습니다.
  - **Metal**: 셰이더를 fast math 없이 컴파일합니다. Metal은 기본으로 fast math를 켜서 블러 누적합의 오차 보정(Kahan) 항이 지워질 수 있고 exp / log / pow 정밀도도 달랐습니다(CUDA, OpenCL, CPU는 원래 IEEE 규칙).
  - **LUT 저장 경로(Windows)**: Save To 경로와 기본 저장 폴더를 UTF-8 / UTF-16으로 다룹니다. 한글 등 ASCII가 아닌 문자가 들어간 폴더(사용자 이름이 한글인 `C:\Users\...` 포함)에 저장하지 못하거나 Result 칸 글자가 깨지던 문제를 고쳤습니다.
  - **색 행렬 초기화**: 여러 렌더 스레드가 처음에 동시에 색공간 행렬을 만들 때 다른 스레드가 덜 만들어진 행렬을 읽을 수 있던 경쟁 상태를 없앴습니다.
  - **Dust Enabled(이전 프로젝트)**: 체크박스가 생기기 전에 저장한 프로젝트를 열면 먼지는 나오는데 체크박스가 꺼져 있고 Style이 비활성으로 보였습니다. 이제 열 때 저장된 먼지 값에 맞춰집니다.
  - **Source / Stock 메뉴**: 한 메뉴를 바꾸면 그 메뉴의 숨김 값만 씁니다(이전에는 둘 다 다시 써서 다른 쪽에 오래된 값이 들어갈 수 있었음). 호스트가 숨김 값을 바꾸면(실행 취소 등) 화면 메뉴가 따라갑니다.
- **쓰이지 않는 컨트롤 비활성화**: Halation & Grain Only와 Camcorder 모드에서는 Negative의 Stock과 Gamut Comp, Lab, Print 컨트롤이 회색으로 비활성화됩니다(값은 그대로 저장). Halation & Grain Only에서는 Push/Pull이 할레이션 세기에 계속 쓰이므로 활성으로 남습니다. 그 밖에 Halation & Grain Only에서는 Camera와 Display 그룹, Camcorder에서는 Halation(Color, Aura & Remjet 포함), Bloom, Grain(하위 그룹 포함), Weave & Breath, Acutance 그룹도 비활성화됩니다.
- **Ilford·Harman 흑백 8종 데이터시트 반영**: HP5 Plus 400, FP4 Plus 125, Pan F Plus 50, Delta 100, Delta 400, Delta 3200, XP2 Super 400, Ortho Plus 80이 Physical density 엔진에서 ILFORD / HARMAN 기술 자료(사용자가 받은 PDF)의 감광곡선과 분광 감도를 씁니다(데이터시트 스톡 18 → 26종). Ortho Plus는 약 565nm 위로 반응하지 않아 빨강이 거의 검게 나옵니다. XP2 Super와 Delta 400 시트의 분광 감도 그림은 각각 HP5 Plus, Delta 3200 시트와 같은 이미지라 그대로 썼습니다. Kentmere Pan 400 시트에는 곡선이 없고 Harman Phoenix 200은 시트가 없어 프리셋 값을 유지합니다. 메뉴와 번호는 그대로입니다. 차트가 이미지뿐이고 노광 축이 상대값이라, 18% 회색 위치는 곡선의 ISO 감도점(D-min + 0.1)에서 Kodak 시트와 같은 규칙(14.5 / ISO)으로 정했습니다(추정). 분광 감도는 텅스텐(2850K) 웨지 스펙트로그램이라 광원을 나눠 등에너지 감도로 바꿨고, 그 결과 빨강에 덜, 파랑에 더 반응합니다(HP5 Plus R/G/B 가중치 약 0.10 / 0.31 / 0.59). Delta 3200은 DD-X 9분 곡선을 EI 3200으로 씁니다. HP5 Plus 400 룩도 이 곡선을 따릅니다. 그레인과 할레이션은 그대로입니다.
- **Fujifilm·Kodak 9종 데이터시트 반영**: Fuji Velvia 50, Provia 100F, Pro 400H, Acros 100(Acros II 시트), Eterna 500T, Eterna Vivid, Eterna 250D와 Kodak Ektachrome E100, Double-X 5222가 Physical density 엔진에서 제조사 시트(사용자가 받은 PDF)의 감광곡선을 씁니다(데이터시트 스톡 26 → 35종). 메뉴와 번호는 그대로이고, 이 스톡을 쓰는 Velvia 50, Eterna 500T, Double-X 5222 룩도 새 곡선을 따릅니다. 추정이 들어간 부분: Fujifilm 영화 필름 매뉴얼에는 Eterna의 감광곡선만 있어, Eterna 500T의 분광 감도는 ETERNA 500 브로슈어(KB-501E, 사용자가 받은 PDF)에서 읽고, Vivid와 250D는 같은 색온도의 Vision3(5219, 5207)에서 빌렸습니다. 염료 모양은 셋 다 Kodak 5219에서 빌렸습니다. Eterna Vivid는 매뉴얼에 있는 Vivid 160(8543) 곡선입니다. 리버설 3종(Velvia 50, Provia 100F, E100)은 회색을 ISO 감도 노광(10 / ISO)에 두면 영사한 베이스가 화면 흰색보다 밝아져, 베이스가 흰색에 닿도록 회색을 0.39 / 0.58 / 0.54스톱 늦게 둡니다(Velvia 100은 이미 맞아 그대로). Velvia 50과 Provia 100F 시트는 B(와 G) 곡선을 세 곡선이 겹치는 곳에서 그리지 않아 나머지의 평균으로 이었습니다. Pro 400H의 네 번째(시안 감광) 층은 따로 모델링하지 않습니다(층간 효과 추정에 포함). Acros II는 D-76 20°C 7분, Double-X는 D-96 6½분(γ 0.66, 권장 감마) 곡선이고, Acros II 분광 감도는 5400K 주광 스펙트로그램에서 광원을 5400K 흑체로 나눴습니다. 그레인과 할레이션은 그대로입니다.
- **Film Engine 기본값을 Physical density로**: 새로 넣은 플러그인과 Look이 Custom인 상태가 모든 룩과 같은 Physical density 엔진으로 시작합니다. 메뉴 번호(0 = Look-based, 1 = Physical density)와 파라미터 이름은 그대로이므로 저장된 프로젝트는 저장된 값을 씁니다. Look-based는 메뉴에서 계속 고를 수 있습니다.

### 1.4.1
- **Look이 Custom으로 바뀌는 조건**: 룩을 고른 뒤 Negative의 Stock을 바꿀 때만 Custom이 됩니다. 다른 항목은 바꿔도 룩 이름이 유지됩니다.
- **감광곡선 보간**: 네거티브, 리버설, Kodak 2383 표를 선형 대신 단조 3차 보간(PCHIP)으로 읽습니다. 데이터시트 샘플값은 그대로이고 샘플 사이에서 기울기가 꺾이지 않습니다(선형과의 차이 0.008D 이하). CPU와 GPU가 같은 식입니다.
- **D-min 하한**: DIR 커플러와 염료 단계에서 농도가 베이스 + 포그(D-min) 아래로 내려가지 않습니다(이전에는 DIR에서 D-min의 절반까지 내려갈 수 있었음). 강한 DIR에서 Velvia 100 등의 하이라이트 색이 조금 바뀝니다.
- **할레이션 광원**: 베이스까지 닿아 돌아오는 빛은 대부분 빨강이라, 광원을 luma 대신 `0.72 R + 0.23 G + 0.05 B`로 계산합니다. 흰 빛은 이전과 같고(Film Look Creator 기준 모양 유지), 빨간 빛은 강하게, 파란 빛은 거의 할레이션이 생기지 않습니다. 아우라도 같은 광원을 씁니다.
- 메뉴·선택 항목(1.4.1): 슬라이더가 아닌 항목(메뉴, 체크박스, 문자열)에는 키프레임이 걸리지 않습니다. **Film Engine**은 Negative 그룹 맨 위로 옮겼습니다. **Source** 메뉴는 알파벳 순, **Stock** 메뉴는 Neutral ~ B&W까지 기존 순서 뒤에 나머지 스톡을 알파벳 순으로 보여 줍니다. 화면용 메뉴와 별도로 이전 번호를 쓰는 숨김 항목(`srcSpace`, `negStock`)을 그대로 두어서 저장된 프로젝트와 Look의 값은 바뀌지 않습니다.
- 사용자용 설명서 `docs/USER_GUIDE.md`(개발자용 내용 제외). Source와 Stock 메뉴의 정렬은 숫자를 크기 순으로 둡니다(Vision3 50D → 200T → 250D → 500T).
- Print 모드(1.4.1): 입력은 항상 Negative 모드의 출력(DaVinci Intermediate 감마)으로 읽으므로 **Source** 메뉴를 숨깁니다.
- 검토 후 되돌린 것: 그레인 점유율 계수(`sqrt(u(1-u))`, 그레인이 회색에서 24 %, 하이라이트에서 절반 이상 약해짐)와 양의 다중 스케일 할레이션 PSF(밝지만 클리핑되지 않은 평평한 면 전체가 주황색으로 밝아짐). 이유와 측정은 `docs/PHYSICAL_FILM_ENGINE_1.4.1.md`.

### 1.4.0
**Physical Film Engine: 제조사 데이터시트 실측 곡선**

- **모든 룩을 Physical density 엔진으로**: 룩을 고르면 Film Engine이 Physical density로 바뀝니다. 필름 룩 15개는 스톡과 그레인 등만 그대로 쓰고, 원본 룩 8개는 물리 엔진이 쓰지 않는 랩과 Print 대신 Physical 컨트롤 값을 갖도록 다시 맞췄습니다(룩 기반 렌더와의 차이 중 룩이 더한 변화분 기준 평균 ΔE 0.4 ~ 3.1). 맞춤 도구는 `tools/lookfit`.
- **Camcorder 그룹을 Print 아래(Display 위)로 이동**.
- **Dust, Hair, Scratches의 양을 모두 절반으로**(모든 단계. Strength는 그대로).
- **Grain의 Style과 Gauge 분리**: 포맷 x ISO 15가지가 한 메뉴였던 Style을 Style(50D / 250D / 500T)과 Gauge(8mm ~ 65mm) 두 메뉴로 나눴습니다. 이전 프로젝트는 불러올 때 두 메뉴가 저장된 포맷과 ISO로 맞춰지며 그림은 바뀌지 않습니다(이전 Style 메뉴는 숨겨진 채로 남음).
- **Bleach Bypass 스톡 전용 그레인**: Film Stock이 Bleach Bypass이면 Grain Style이 Bleach Bypass 10% ~ Full(10% 단위 10개, 기본 30%)로 바뀌고, 50D / 250D / 500T 그레인 대신 블리치 바이패스 은 입자 그레인만 나옵니다(세고, 작고 또렷하며, 색이 빠지고, 밀도가 높은 곳에 더 붙음). 다른 스톡에서는 이 메뉴가 보이지 않습니다. 스톡이 없는 Halation & Grain Only 모드에서는 Style에서 50D / 250D / 500T와 Bleach Bypass 10% ~ Full을 함께 고를 수 있습니다. 포맷은 Gauge에서 고릅니다.

- 데이터시트가 있는 18개 스톡(Vision3 50D / 250D / 200T / 500T, Cinestill 50D / 400D / 800T, Portra 160 / 400 / 800, Ektar 100, Gold 200, Ultramax 400, Tri-X 400, T-Max 100 / 400, Superia 400, Velvia 100)이 데이터시트의 **감광곡선(채널별 농도, PDF 벡터에서 추출)**을 씁니다. Cinestill은 같은 계열 Vision3 데이터를 상자 감도로 씁니다.
- **분광 감도**는 미리 계산해 장면 → 층 노광 **색 섞임 행렬**로, **염료 분광 농도**는 네거티브 → 인화 농도 **프린트 보정 행렬**과 2383 염료 → 화면 변환으로 바꿔 넣었습니다(런타임 분광 계산 없음, RGB 농도 구조 유지).
- **2383 프린트**도 Kodak의 실측 곡선(END)과 염료·분광 감도로 바꿨습니다. Print / Scan 메뉴의 이름이 "Kodak 2383 print (datasheet)"가 되었습니다(값은 그대로).
- 데이터시트가 없는 스톡(스타일 프리셋, Reala Ace, Classic Neg, Lomography 등)은 프리셋 값을 그대로 쓰고, 프린트만 실측 2383을 거칩니다. 그래서 물리 모드에서 이 스톡들의 프린트 톤도 조금 바뀝니다(검은색이 약간 들뜸: -6스톱 0.047 → 0.074).
- 디지털화 도구와 추출한 곡선은 `tools/filmdata/`에, 방법과 한계는 `docs/PHYSICAL_FILM_ENGINE_1.4.0.md`에 있습니다. CPU와 GPU가 같은 테이블과 식을 쓰며 패리티 테스트(67개 스톡 모두)를 통과합니다.

**Physical Film Engine: 현상·프린트 효과 (spektrafilm 참고)**

spektrafilm(Andrea Volpato의 스펙트럼 기반 필름 시뮬레이션)이 다루는 현상·프린트 단계의 개념을 참고해, CoGem Pro의 농도 모델에 맞는 식으로 새로 구현했습니다. spektrafilm의 코드, 스톡 데이터(스펙트럼·곡선), LUT는 쓰지 않았습니다.
- **DIR 커플러**와 그 **확산**(층 사이 억제로 채도, 경계 인접 효과로 국부 대비), **네거티브·프린트 블리치 바이패스**(은 잔류), **프린트 프리플래시**, 물리 모드의 **Push/Pull 현상**을 추가했습니다(16장).
- 새 항목은 모두 0이 기본이라 기존 프로젝트의 그림이 바뀌지 않습니다. 단, 물리 모드에서 Push/Pull이 0이 아닌 프로젝트(Look 중 Push/Pull을 쓰는 것 포함)는 이제 Push/Pull이 현상으로 반영됩니다.
- 물리 모드의 네거티브가 세 단계(층 현상 → DIR → 염료·은)로 나뉘었고, 플레인은 네거티브 투과율 대신 농도를 담습니다(GPU 커널 `k_phys_layers` / `k_phys_dir` / `k_phys_finish`).
- 버전의 주·부 번호가 바뀌어(1.4) Resolve가 새 파라미터를 다시 읽습니다.

### 1.3.2
**Physical Film Engine 검수 수정**
- **출력이 어둡고 흰색이 0.57에서 멈추던 문제**: 2383 프린트의 투과율(선형광)을 디스플레이 코드값으로 그대로 내보내, 18% 회색이 0.149(Look-based 0.458)였고 가장 밝은 흰색도 0.57이었습니다. 이제 프린트 베이스를 흰색으로 정규화하고 디스플레이 감마로 인코딩합니다. 2383의 최대 농도도 1.86에서 실제 2383 수준(약 4.1)으로 올려 검은색이 떠 보이지 않게 했고, 회색이 중성으로 프린트되도록 채널별 중심을 맞췄습니다(회색 0.462, -6스톱 0.047, +6스톱 0.939).
- **Neutral positive scan이 네거티브 그대로 나오던 문제**: 스캔 식의 부호가 반대여서 밝은 곳이 어둡게 나왔고 값이 4를 넘었습니다. 이제 기준 네거티브를 중심으로 반전해 회색이 18%로 돌아오는 포지티브 스캔입니다.
- **Negative 모드가 반전된 네거티브를 내보내던 문제**: 이제 포지티브 스캔을 내보내 Look-based와 같이 그레이딩할 수 있고, Print 모드가 이를 되돌려 Negative → Print가 Full과 같습니다(테스트 추가).
- **먼지의 밝고 어두운 방향이 반대이던 문제**: 먼지가 네거티브 투과율에 적용되어, 흰 먼지는 검게, 검은 먼지는 희게 프린트되었습니다. 그레인도 장면 밝기로 계산하는 톤별 양(Shadows / Highlights)과 노출 보존 표가 투과율에 적용되어 뒤집혀 있었습니다. 이제 둘 다 네거티브를 노광하기 전에 적용합니다.
- **프린터 라이트 방향**: Invert Lights(기본 켜짐)를 무시해 Look-based와 반대로 움직였습니다. 이제 같은 방향이며 Invert Lights도 물리 모드에서 쓸 수 있습니다.
- **Print Contrast**: 프린터 노출 0을 중심으로 늘려 회색 밝기까지 바뀌었습니다. 이제 회색을 중심으로 늘립니다.
- **메뉴 그룹이 모두 닫힌 상태로 시작**: 플러그인을 처음 넣으면 모든 그룹(Camera, Negative, Halation, Grain 등)이 닫혀 있습니다. 이전에는 Camcorder, Physical Film Engine, Halation, Grain, Dust, LUT Generator 등이 열려 있었습니다. 이미 노드에 넣은 플러그인은 Resolve가 기억하는 상태를 따를 수 있습니다.
- **룩 수정 시 Custom 표시**: 룩을 고른 뒤 다른 항목을 바꾸면 Look 메뉴가 Custom으로 바뀝니다. 룩 적용과 프로젝트 불러오기는 해당하지 않고, 룩에 속하지 않는 설정(6장)은 바꿔도 룩 이름이 유지됩니다.
- **기타**: 모드에 맞지 않는 물리 컨트롤 비활성화, Halation & Grain Only / Camcorder에서 Film Engine 비활성화, GPU 테스트의 printf 형식 오류(정의되지 않은 동작) 수정, 그레인·먼지·할레이션을 함께 켠 물리 모드 GPU 패리티 테스트 추가.
- 알려진 한계(변경 없음): 물리 모드는 스톡의 채도 압축(satComp: Reala Ace, Classic Neg)과 하이라이트/그림자로 갈리는 색 편향을 쓰지 않고, 색 편향을 곡선 전체의 이동으로 근사합니다.

### 1.3.1
**새 기능: Physical Film Engine**
- 기존 Look-based 엔진과 67개 프리셋을 유지하면서, 모든 스톡을 공통 농도 기반 파이프라인으로 처리하는 Physical density 엔진을 추가했습니다.
- 각 스톡의 기존 파라미터를 네거티브 레이어 특성으로 변환하고, 네거티브 노출 → 채널별 특성곡선 → 농도/투과율 → 프린터 노출 → 프린트 농도/투과율 흐름을 구현했습니다.
- Negative > Stock에서 Portra, Vision3, Fuji, Kodak, Ilford, 흑백 및 크로스 프로세스 등 기존 67개 스톡을 선택할 수 있습니다. 모든 변환값은 기존 룩 파라미터에서 만든 근사값이며 실측 필름 데이터는 아닙니다.
- Physical density 선택 시 기존 룩 기반 Lab / Print 컨트롤은 비활성화하고, Negative > Stock, 프린터 라이트 및 Use GPU를 사용할 수 있습니다. CUDA / OpenCL / Metal 커널에서 동일한 농도 수식을 실행합니다.
- 물리 엔진의 농도 단조성, 네거티브/포지티브 극성, 67개 스톡의 CPU 처리와 대표 스톡의 CPU/GPU 패리티를 테스트에 추가했습니다.

### 1.2.1
**새 기능**
- **Dust Style에 Minimum 추가**: Very Light의 절반 정도만 나오는 가장 적은 먼지 양으로, 메뉴 맨 앞에 있습니다(Minimum, Very Light, Light, Normal, Heavy, Very Heavy). 먼지 크기는 Very Light와 같습니다. 엔진은 프로젝트에 함께 저장되는 숨은 값(dustStyle)을 읽고 메뉴는 불러올 때 그 값으로 다시 맞추므로, 기존 프로젝트의 먼지는 그대로입니다(먼지를 끈 상태로 저장한 프로젝트에서 Style을 바꿔 두었다면, 다시 켤 때 한 칸 아래 항목이 보일 수 있음).
- **Look 프리셋의 먼지 값**: 메뉴 위치가 아니라 먼지 양의 이름(Light, Normal 등)으로 적어, 메뉴 순서가 바뀌어도 각 Look은 이전과 같은 이름의 먼지 양을 보이고 같은 먼지를 그립니다(테스트로 확인). Minimum을 쓰는 Look은 없습니다.

**성능(GPU, 특히 macOS Metal)**
- **작은 반경의 블러를 픽셀 단위 병렬 커널로**: 그레인, 그레인 가장자리 강조, 미세 디테일처럼 반경이 몇 픽셀인 블러(UHD 기본 설정에서 한 프레임의 블러 54번 전부)를 한 픽셀당 작업 하나로 계산하는 커널(`k_boxHd`/`k_boxVd`)로 바꿨습니다. 이전 슬라이딩 윈도우 커널은 한 번에 작업이 1.6만~2만 개뿐이라 GPU 대부분이 놀았고, 가로 방향은 메모리 접근도 흩어져 있었습니다. 반경이 13 이상이면 슬라이딩 윈도우를 그대로 쓰되 동시 작업 수를 약 6.5만 개로 늘렸습니다. 결과는 CPU 엔진과 같습니다(패리티 테스트, 슬라이딩 윈도우 경로도 따로 검사).
- **Metal에서 프레임 중간의 GPU 대기 제거**: 버퍼에 쓸 때마다(파라미터, 그레인 표, 먼지 목록) 그때까지의 작업을 제출하고 끝날 때까지 기다렸고, 버퍼를 놓을 때도 기다렸습니다. 이제 쓰려는 버퍼를 대기 중인 작업이 실제로 쓰고 있을 때만 기다립니다.
- **Resolve의 Metal 큐에서는 프레임 끝에 기다리지 않음**: 작업을 제출만 하고 돌아가, Resolve가 다음 프레임을 준비하는 동안 GPU가 계산합니다. 같은 큐에서 Resolve의 이후 작업은 이 작업 뒤에 실행됩니다. 동시에 진행 중인 프레임은 최대 하나이며, 그 프레임이 쓰는 버퍼를 CPU가 건드리기 전에는 기다립니다.

**버그 수정**
- **메뉴가 바뀐 뒤 Resolve가 예전 메뉴를 보이던 문제**: Resolve는 플러그인의 파라미터와 메뉴를 캐시(`OFXPluginCacheV2.xml`)에 저장해 두고, 플러그인 버전(주.부 번호)이 같으면 다시 읽지 않을 수 있습니다. 그러면 메뉴 글자는 예전 순서인데 동작은 새 순서를 따라 먼지가 다르게 나옵니다. 이제 Windows·macOS 설치 프로그램(과 macOS의 `install.sh`)이 설치 후 이 캐시 파일을 지워, Resolve가 다음 실행 때 플러그인을 다시 읽습니다. 설치 중에는 Resolve를 꺼 두세요(켜져 있으면 종료할 때 캐시를 다시 쓸 수 있음). Linux는 Blackmagic이 캐시 위치를 밝히지 않아 지우지 않습니다.
  - 수동으로 지우려면 Resolve를 끄고 다음 파일을 삭제합니다. Windows `%APPDATA%\Blackmagic Design\DaVinci Resolve\Support\OFXPluginCacheV2.xml`, macOS `~/Library/Application Support/Blackmagic Design/DaVinci Resolve/OFXPluginCacheV2.xml`.

### 1.2.0
**버그 수정**
- **품질 검수 결과 수정**:
  - **채도 높은 하이라이트**: 일부 스톱(Velvia, Kodachrome, Ektar 등 17종)에서 채도가 높은 색의 한 채널이 네거티브 단계에서 0 아래로 밀려, 밝은 빨강·초록이 노랑·주황에 고정되고 순수한 파랑은 노출을 올려도 밝아지지 않았습니다. Cross-Process는 +7스톱 이상의 흰 하이라이트가 갑자기 노랗게 꺾였고, Negative 모드 출력이 -221까지 내려갔습니다. 이제 채널을 가장 밝은 채널의 작은 비율(약 1%) 이상으로 부드럽게 유지해, 정상 노출의 색은 거의 그대로이고 아주 밝은 색은 흰색으로 풀립니다.
  - **그레인 크기의 해상도 의존**: 5장 Grain의 "그레인의 동작" 참고.
  - **Lab Contrast의 꺾임**: 18% 회색에서 기울기가 약 20% 끊겨 부드러운 그라데이션에 선이 보일 수 있었습니다. 이제 약 반 스톱에 걸쳐 매끄럽게 이어집니다.
  - **Color Density의 꺾임**: 회색을 지나며 색 기운이 바뀌는 스톡(Portra 4%, Velvia 7%, Cross-Process 60%)에서 회색 지점에 기울기 꺾임이 있었습니다. 이제 매끄럽습니다(Cross-Process에서 Density를 극단으로 줄 때만 1/4스톱에 걸친 완만한 굽힘이 남음).
- **Windows 빌드 실패(Visual Studio 2026)**: CUDA 커널을 미리 컴파일하는 단계가 nvcc 12.0 + MSVC 14.52 조합에서 표준 라이브러리 헤더 검사(`STL1002`)로 실패해 설정이 중단되었습니다. nvcc는 호스트 컴파일러의 헤더까지 읽기 때문에 `-allow-unsupported-compiler`로도 막을 수 없었습니다. 이제 PTX를 NVRTC로 만들어(`tools/gen_ptx.cpp`) 호스트 컴파일러와 무관하며, 실행 시점 경로와 같은 컴파일러·같은 소스를 씁니다. CI는 전체 CUDA Toolkit 대신 NVIDIA의 NVRTC pip 패키지(12.0)만 설치합니다. Linux CI가 수 GB의 툴킷 설치 파일로 디스크가 가득 차던 문제(`No space left on device`)도 이것으로 해결됩니다.
- **그레인 노출 보존과 농도별 질감**: 강한 그레인이 그림자를 최대 약 +1스톱 밝게 하던 문제를 고쳤고, 그레인 질감이 네거티브 농도를 따르게 했습니다(5장 Grain).

**새 기능**
- **필름 스톡 22종 추가(67종)**: 컬러 15종(Kodak Vision3 200T, Kodachrome 64, Pro Image 100, Gold 100, Fuji Pro 160NS, Reala 100, Velvia 100, Eterna 250D, Cinestill 50D, 400D, Lomography Color 800, Metropolis, Harman Phoenix 200, Fuji Reala Ace, Fuji Classic Neg), 흑백 7종(Ilford Delta 400, XP2 Super 400, Ortho Plus 80, Kodak T-Max P3200, Fomapan 400, Kentmere 400, Rollei Retro 400S). 기존 스톡과 마찬가지로 측정값이 아닌 특징 기반 근사값입니다(7장). 메뉴 끝에 붙여 기존 프로젝트의 스톡 선택은 그대로입니다.
- **스톡 채도 압축**: 채도가 높은 색일수록 더 많이 눌러 주는 스톡 항목을 추가했습니다(CPU와 GPU 같은 식, Fuji Reala Ace와 Classic Neg가 사용). 무채색은 바뀌지 않고, 이 값이 0인 다른 스톡의 결과는 이전과 같습니다.

### 1.1.2
**버그 수정**
- **엔비디아 GPU면 CUDA로 동작**: 이전에는 CUDA 커널을 실행 시점에 NVRTC로 컴파일해서, NVRTC가 들어 있는 CUDA Toolkit을 설치한 PC에서만 CUDA를 쓸 수 있었습니다(대부분의 PC는 OpenCL 또는 CPU로 처리됨). 이제 빌드할 때 커널을 PTX로 미리 컴파일해 넣어, NVIDIA 드라이버만 있으면 GTX 900 시리즈 이후 모든 GPU에서 CUDA로 동작합니다. 특정 GPU에 맞춘 설정은 없고 드라이버가 설치된 GPU에 맞게 변환합니다. NVRTC 경로는 PTX를 읽지 못하는 오래된 드라이버용 대체 수단으로만 남았습니다.
- **새 GPU에서 CUDA를 쓰지 못하던 문제**: CUDA 커널은 NVRTC로 GPU 아키텍처에 맞춰 컴파일하는데, 설치된 NVRTC가 GPU보다 오래되면 컴파일이 실패해 CUDA를 쓰지 못했습니다(예: RTX 50 시리즈는 compute_120이 필요해 NVRTC 12.8 이상이 있어야 하지만, 12.0~12.7도 같은 파일명이라 그대로 선택됨). 이제 NVRTC가 지원하는 가장 높은 아키텍처로 컴파일하고 드라이버가 새 GPU용으로 변환합니다. 실제로 쓴 아키텍처는 GPU 로그에 남습니다.
- **NVRTC가 없을 때 프레임 실패**: NVRTC는 그래픽 드라이버에 포함되지 않고 CUDA Toolkit에 들어 있습니다. Toolkit이 없는 PC에서 Resolve가 CUDA 모드로 렌더하면 프레임이 실패했습니다. 이제 드라이버만으로 Resolve의 GPU 프레임을 읽고 써서 CPU 엔진으로 처리합니다(커널 컴파일이나 GPU 자체 테스트가 실패해도 같음). 자체 컨텍스트 경로는 전처럼 OpenCL로 넘어갑니다.
- **VRAM이 계속 쌓이던 문제**: GPU 버퍼 풀이 한 번 쓴 크기의 버퍼를 모두 계속 잡고 있어, 뷰어 해상도나 타임라인 해상도가 바뀔 때마다 VRAM 사용량이 늘었습니다(8K 한 크기에 약 1.5GB). 이제 4프레임 동안 쓰지 않은 크기의 버퍼는 반납하고, 할당에 실패하면 남는 버퍼를 모두 비운 뒤 한 번 더 시도합니다. 같은 해상도로 렌더하는 동안에는 전처럼 새로 할당하지 않습니다.

### 1.1.1
**새 기능**
- **Source 메뉴**: 항목을 "감마 / 색공간"으로 표기합니다(예: `Sony S-Log3 / S-Gamut3.Cine`). Sony S-Log2 / S-Gamut, Nikon N-Log / Rec.2020, DJI D-Log / D-Gamut, Leica L-Log / Rec.2020, Canon Log / Cinema Gamut을 추가했습니다(23종, 8장). 메뉴 번호는 그대로라 기존 프로젝트는 같은 소스로 열립니다.

**버그 수정**
- **Canon Log 2 / Canon Log 3 노출 오류**: 비디오 레인지 변환이 빠져 있어 같은 영상을 C-Log2는 약 0.08스톱, C-Log3는 약 0.16스톱 밝게 읽었습니다. Canon 규격(v1.2 상수)대로 고쳐 18% 회색이 C-Log2 0.398(10비트 407), C-Log3 0.343(351)로 맞습니다. 이 소스를 쓰던 노드는 그만큼 어두워집니다(맞는 노출로 돌아옵니다).
- **CUDA 초기화 경쟁**: Resolve가 여러 스레드에서 동시에 렌더를 시작하면 CUDA 드라이버를 불러오는 코드가 겹쳐, 한 스레드가 CUDA를 쓸 수 없다고 잘못 판단하거나 준비 중인 함수 포인터를 읽을 수 있었습니다. 이제 한 번만, 잠금 안에서 불러옵니다.
- **CUDA 버퍼 쓰기 순서**: 프레임 중간에 파라미터 블록과 먼지 데이터를 GPU 버퍼에 쓸 때, 복사가 Resolve 스트림과 순서가 보장되지 않는 기본 스트림에서 실행되었습니다. 앞선 커널이 읽는 중인 버퍼를 덮어쓰거나 복사가 끝나기 전에 커널이 시작될 수 있었습니다. 이제 스트림 작업이 끝난 뒤 같은 스트림에서 복사하고 완료까지 기다립니다(Metal 백엔드와 같은 규칙, OpenCL은 원래 문제없음). 4K에서 가끔 보고된 가로 줄무늬와 관련이 있을 수 있으나 실제 GPU에서는 확인하지 못했습니다.
- **CUDA 리소스 정리**: CUDA 장치를 정리할 때 커널 모듈을 해제하지 않았고, 자체 컨텍스트로 잡은 Primary Context 참조(초기화 실패 경로 포함)를 놓지 않았습니다. 이제 `cuModuleUnload`와 `cuDevicePrimaryCtxRelease`로 해제합니다. Resolve의 컨텍스트는 해제하지 않습니다.

### 1.1
- **Camcorder 모드와 Camcorder 그룹**: 일반 카메라 영상을 가정용 캠코더 느낌으로 바꿉니다. Hi8 / MiniDV / VHS-C / HDV 스타일, Gamma(Video / Natural)와 Softness, Detail, Chroma Bleed, Noise, Saturation, Highlight Clip, Black Lift, Interlace. CPU와 GPU(CUDA / OpenCL / Metal) 모두 지원하고, LUT 제너레이터는 이 모드의 톤과 색만 굽습니다.
- 내부 플러그인 ID가 `com.cogem.CoGemPro`로 바뀌었고, Style 메뉴의 포맷 순서가 크기 순(s8mm, s16mm, s35mm, ff35mm, 65mm)이 되었습니다.
- 코드 리뷰: Output 메뉴와 Use GPU가 실제로 적용되지 않던 문제, No Remjet에서 GPU의 아우라가 3배 강하던 문제, Resolve GPU 프레임 경로에서 GPU를 쓸 수 없을 때 렌더가 실패하던 문제를 고쳤고, CPU 엔진을 약 10~20% 빠르게 했습니다.

### 1.0
1.0은 개발 중이던 빌드(내부 번호 2.0.0)를 정리해 첫 정식 번호로 붙인 버전입니다. 포함된 기능:
- **룩**: 필름 룩 15개와 오리지널 룩 8개, 이전/다음 룩 버튼, LUT 제너레이터.
- **할레이션**: Film Look Creator를 기준으로 맞춘 밝은 면 바깥쪽의 호박색 띠, Color와 Aura & Remjet 하위 그룹, Sharpness(-1~1).
- **그레인**: Style(포맷 x ISO 15가지, 풀프레임 35 포함), 연속으로 움직이는 Size와 Softness, Shadows / Midtones / Highlights, Dust 하위 그룹(Very Heavy 추가), Automatic Time Offset.
- **블룸, 필름 브리딩, 게이트 위브, 아큐턴스, Print의 Telecine**, 18가지 Source와 4가지 Display, Halation & Grain Only 모드.
- **GPU**: CUDA / OpenCL / Metal, Resolve의 GPU 프레임 직접 사용, 강화된 시작 시 자체 테스트.
- **메뉴 정리**: Filmbox 스타일의 Halation / Grain 메뉴, 짧은 라벨, 이전 프로젝트 호환.

## 15. 면책과 상표
이 플러그인은 독자 구현이며 Kodak, Fujifilm, Agfa, Ilford, Cinestill, Blackmagic Design, Filmbox, Dehancer와 관련이 없습니다. 스톡, 룩, 제품 이름은 비교와 설명을 위한 참고 이름일 뿐입니다. 스톡과 룩의 값은 측정값이 아닌 근사값입니다.

## 16. Physical Film Engine (1.3.1, 1.3.2 수정, 1.4.0 현상·프린트 효과와 데이터시트 프로파일)

**Film Engine → Physical density**(새로 넣은 플러그인의 기본값)에서는 기존 67개 스톡 프리셋 모두가 공통 농도 기반 파이프라인으로 처리됩니다. Look-based 경로는 별도로 유지하며, 이미 저장된 노드는 저장된 Film Engine 값을 그대로 씁니다.

### 처리 흐름

1. 입력 색공간을 작업 RGB로 변환하고 카메라 노출·화이트밸런스를 적용합니다.
2. 데이터시트가 있는 스톡: 분광 감도로 맞춘 색 섞임 행렬로 장면을 층별 노광으로 바꾸고, 층간 효과(추정값)를 더한 뒤 데이터시트의 채널별 감광곡선 테이블로 네거티브 농도를 구합니다. 데이터시트가 없는 스톡: 기존 파라미터(채널별 기울기·색 편향·크로스토크·색 혼합 행렬·채도·모노크롬 가중치)를 레이어 특성으로 변환합니다.
3. 데이터시트가 없는 스톡은 장면 노출을 로그 노출량으로 바꾸고 채널별 toe / straight-line / shoulder 응답으로 네거티브 농도를 계산합니다.
4. 할레이션·블룸·그레인·먼지는 네거티브를 노광하기 전에 장면 노출에 적용합니다(Look-based 엔진과 같은 위치·같은 방식이라 그레인의 톤별 양, 노출 보존, 먼지의 밝고 어두운 방향이 같음). 1.4.1부터 할레이션 광원은 R에 무게를 둔 `0.72 R + 0.23 G + 0.05 B`입니다.
5. 염료층 혼합과 채널 상호작용을 농도 영역에서 적용한 뒤 `T = 10^(-D)`로 네거티브 투과율을 구합니다.
6. 네거티브 농도를 프린트 보정 행렬로 인화 농도로 바꿔 프린터 노출을 계산하고(현상소처럼 각 네거티브의 회색이 중성으로 프린트되도록 타이밍), Kodak 2383 실측 특성곡선(END)과 염료 → 화면 변환(흰색 = 프린트 베이스)을 적용합니다. 또는 Neutral Positive Scan(스톡의 회색 농도를 중심으로 반전한 장면 기준 선형값)을 씁니다. 리버설(Velvia 100)은 프린트하지 않고 자체 염료로 영사한 모습을 보여 줍니다.
7. 디스플레이 감마로 인코딩해 선택한 출력 색공간으로 변환합니다.

모드별 동작: **Full**은 위 전체, **Negative**는 프린트 대신 네거티브의 포지티브 스캔(DaVinci Intermediate)을 내보내고, **Print**는 그 스캔을 다시 네거티브로 되돌려 프린트합니다(Negative → Print = Full). Negative 모드에서는 프린트 컨트롤이, Print 모드에서는 네거티브 컨트롤이 비활성화됩니다. Halation & Grain Only와 Camcorder에서는 Film Engine을 쓰지 않습니다.

### 사용 방법

- **Negative > Stock:** Portra, Vision3, Ektar, Gold, Fuji, 흑백, 크로스 프로세스 등 기존 67개 프리셋에서 필름 룩을 선택합니다.
- **Physical Film Engine > Print / Scan:** Kodak 2383 print (datasheet), Neutral positive scan, Linear, Cineon Film Log, Fujifilm 3513DI print (datasheet), Kodak Endura Premier paper (datasheet) 중 하나를 고릅니다. Linear는 Neutral positive scan과 같은 반전 스캔을 디스플레이 감마 없이 장면 기준 선형값으로 내보내고(Output은 원색만 적용), Cineon Film Log는 네거티브의 인화 농도를 Cineon 코드값(0.002D / 코드, 회색은 Cineon 곡선의 0.18 위치인 467.8)으로 내보냅니다(Output 무시). 프린터 라이트와 Printer Exposure는 이 둘에서 스캔 노출로 작동합니다.
- **Exposure Offset / Negative Contrast:** 네거티브 노출과 콘트라스트를 조절합니다.
- **Printer Exposure / Print Contrast:** 프린트 단계의 노출(+: 프린터 빛이 많아져 어두운 프린트)과 콘트라스트(회색을 중심으로)를 조절합니다. Print Contrast는 2383 프린트에서만 씁니다.
- **Lab > Push/Pull (1.4.0):** 물리 모드에서는 현상으로 동작합니다. 같은 노출에서 농도가 늘고(+1에서 회색 0.46 → 0.61) 곡선이 가팔라지며 포그가 조금 늘어납니다. Pull은 반대입니다. 노출 부족을 푸시로 보정하는 실제 사용법과 같습니다.

### 현상·프린트 효과 (1.4.0)

DIR Diffusion(기본 25µm) 외에는 모두 0이 기본입니다.

| 항목 | 범위 | 하는 일 |
|---|---|---|
| DIR Couplers | 0 ~ 1 | 층간 효과(인터이미지)를 스톡 고유 값에 더합니다(1에서 두 배; 데이터시트가 없는 스톡은 데이터시트 스톡의 중앙값만큼). 각 층이 같은 평균 노광의 무채색보다 더 현상된 만큼 다른 두 층을 억제하므로 무채색은 그대로이고, 색은 중간톤에서 가장 많이 진해집니다. 흑백 스톡에는 영향이 없습니다. |
| DIR Diffusion (um) | 0 ~ 150 µm | 억제제가 필름 위에서 퍼지는 거리(가우스 σ, 기본 25µm; 화면 크기는 Grain Gauge를 따름). 넓은 색 면은 그대로이고 가는 색 디테일은 층간 효과를 덜 받으며, 색 경계 너머로 조금 번집니다. 0이면 픽셀마다 따로 계산합니다. |
| Negative Bleach Bypass | 0 ~ 1 | 네거티브에 은을 남깁니다(현상 농도를 따르는 무채색 농도와 낮은 채도). 회색의 은은 타이밍처럼 빼서 회색 밝기는 그대로이고 대비가 오르며 색이 빠집니다. |
| Print Preflash (%) | 0 ~ 10 | 프린트에 회색 노출의 몇 %를 고르게 미리 노광합니다. 하이라이트가 농도를 얻어 부드럽게 눌립니다. |
| Print Bleach Bypass | 0 ~ 1 | 프린트에 은을 남깁니다. 검은색이 더 깊어지고 대비가 오르며 색이 빠집니다. |

Preflash와 Print Bleach Bypass는 현상소의 타이밍처럼 프린터 노출을 자동으로 맞춰 회색이 원래 밝기로 프린트되게 하고, 2383 프린트에서만 씁니다(스캔에는 프린트가 없음). 네거티브 쪽 항목(DIR, Negative Bleach Bypass, Push/Pull)은 Full·Negative 모드에서, 프린트 쪽 항목은 Full·Print 모드에서 켜집니다. 처리 순서는 노출 → 층별 광산란(Film Sharpness) → 층별 현상(Push/Pull, 층간 억제와 그 확산) → 인접 효과(Film Sharpness) → 염료·채도 → 은 잔류 → 프린트(프리플래시 → 프린트 곡선 → 은 잔류) → 디스플레이입니다. CPU와 GPU(CUDA·OpenCL·Metal)가 같은 식을 쓰며 패리티 테스트로 확인합니다.
- **Lab > Light Red / Green / Blue, Invert Lights:** 프린트(또는 스캔) 단계의 채널별 프린터 라이트입니다. 방향은 Look-based 엔진과 같습니다(Invert Lights 포함).
- **Use GPU:** 활성화하면 호스트 GPU 또는 플러그인 GPU 렌더러를 사용합니다. CUDA, OpenCL, Metal이 지원되며 실패 시 CPU 경로로 폴백합니다.

### 노출 계산 (다음 버전)

데이터시트 스톡은 장면의 색(Rec.709 선형)을 루트 다항식 e = R · (r, g, b, √rg, √gb, √rb)로 각 감광층의 노광으로 바꿉니다. 행의 합이 1이라 무채색은 세 층에 똑같이 노광되고, 빛이 두 배면 노광도 정확히 두 배입니다. R은 `tools/filmdata/gen.py`가 실제 반사율 68개의 층 노광(광원 × 반사율 × 데이터시트 분광 감도)에 로그 노광 최소제곱으로 맞춥니다. 이전의 3×3 행렬보다 고채도 색에서 차이가 크고(보통 색은 ΔE2000 약 1), 실제 반사율 기준 오차는 약 35% 작습니다. 데이터시트가 없는 프리셋 스톡은 채널을 그대로 읽습니다.

### 필름 선예도 Film Sharpness (MTF) (다음 버전)

**Film Sharpness (MTF)**: Off / Datasheet, 기본 Datasheet. 각 스톡 데이터시트의 MTF 차트를 층(R/G/B)별로 재현합니다. 두 가지가 합쳐진 결과입니다.

- **광산란**: 빛이 유제 안에서 퍼져 층의 노광이 흐려집니다(현상 전, 노광에 적용). 아래층(빨강 감광층)일수록 보통 더 흐립니다.
- **인접 효과**: 현상 중 진한 부분 옆은 현상액이 지치고 옅은 부분 옆은 새 현상액이 들어와, 경계의 진한 쪽은 더 진해지고 옅은 쪽은 더 옅어집니다(현상 후, 농도에 적용). 데이터시트 MTF가 낮은 주파수에서 100%를 넘는 부분이 이것입니다.

필름 위 크기(µm)로 정해지므로 화면에서의 크기는 **Grain > Gauge**를 따릅니다(8mm 5.79mm, 16mm 12.52mm, 35mm 24.89mm, ff35mm 36mm, 65mm 52.48mm 폭을 영상 폭으로 봄). 같은 해상도라도 8mm는 많이 부드러워지고 65mm는 거의 그대로입니다. 1920 폭 Super 35에서는 산란이 1픽셀보다 작아 차이가 작고, 인접 효과(경계에서 몇 픽셀)가 주로 보입니다. DIR Diffusion은 층 사이 억제(색)가 퍼지는 거리로 별개입니다.

- 데이터: 16장의 차트를 읽었습니다(Vision3 50D / 250D / 200T / 500T, Portra 160 / 400 / 800, Ektar 100, Ektachrome E100, T-Max 100 / 400, Tri-X, Double-X, Velvia 50, Provia 100F, Pro 400H). 층별 차트는 Kodak 컬러 필름뿐이고, 흑백과 Fujifilm 시트는 한 곡선이라 세 층에 같게 씁니다. 모델은 차트에 맞춘 근사이며 대부분 로그 응답 기준 오차 2~5% 이내입니다(`tools/filmdata/gen.py` 보고).
- 차트가 없는 스톡은 같은 계열에서 빌려 씁니다(추정): Gold 200 / Ultramax 400 → Portra 400, HP5 Plus → Tri-X, FP4 Plus / Pan F Plus / Delta 100 / Ortho Plus / Acros → T-Max 100, Delta 400 / 3200 → T-Max 400, XP2 Super → Portra 400 녹색층, Superia 400 → Pro 400H, Velvia 100 → Velvia 50, Eterna 500T / Vivid / 250D → Vision3 500T / 200T / 250D. 데이터시트가 없는 프리셋 스톡은 컬러는 Vision3 500T, 흑백은 Tri-X 값을 씁니다.
- Physical density 엔진의 Full·Negative 모드에서만 작동합니다. 장면의 아주 밝은 점은 산란으로 주변에 조금 번집니다(할레이션과는 별개, 훨씬 좁음).

### 데이터시트 프로파일 (1.4.0)

| 스톡 | 데이터시트 | 비고 |
|---|---|---|
| Kodak Vision3 50D / 250D | 5203 / 5207 | 차트가 이미지뿐이라 이미지에서 선을 따라 읽음, 염료는 5219(같은 Vision3 염료) |
| Kodak Vision3 200T / 500T | 5213 / 5219 | PDF 벡터 |
| Cinestill 50D / 400D / 800T | 5203 / 5207 / 5219 | 상자 감도 기준(0 / -0.68 / -0.68스톱), 할레이션 배율은 기존 값 |
| Kodak Portra 160 / 400 / 800, Ektar 100, Gold 200, Ultramax 400 | E-4051 / E-4050 / E-4040, E-4046, E-7022, E-7023 | 중성 염료만 있어 단일 염료 모양은 5219에서 |
| Kodak Tri-X 400, T-Max 100, T-Max 400 | F-4017, F-4016, F-4043 | 권장 현상(D-76) 곡선, 흑백은 중성으로 표시 |
| Ilford HP5 Plus, FP4 Plus, Pan F Plus, Delta 100 / 400 / 3200, XP2 Super, Ortho Plus | ILFORD / HARMAN 기술 자료(다음 버전에서 추가) | 이미지 차트, 상대 노광 축: 회색은 ISO 감도점에서 추정. 현상: HC 1+31 6½ / 8 / 4분, ID-11 8½분(Delta 100), 8분 24°C(Delta 400), 8분 Ḡ0.62(Ortho), DD-X 9분(Delta 3200, EI 3200), C-41(XP2). 분광 감도는 텅스텐 웨지 스펙트로그램에서 광원을 나눔 |
| Fuji Superia 400 | Superia X-TRA 400 | 상대 분광 감도(모양만), 프린트 보정은 Kodak 염료 모양 |
| Fuji Velvia 100 | Velvia 100 | 리버설: 프린트 대신 자체 염료로 영사 |
| Fuji Velvia 50, Provia 100F, Kodak Ektachrome E100 | AF3-960E, AF3-036E, E-4000(다음 버전에서 추가) | 리버설, 자체 분광 감도·단일 염료. 베이스가 화면 흰색에 닿도록 회색 위치를 조정(+0.39 / +0.58 / +0.54스톱). Provia 100F는 이미지 차트(색별 마스크) |
| Fuji Pro 400H | AF3-176E(다음 버전에서 추가) | 자체 분광 감도, 중성 염료만 있어 단일 염료 모양은 5219에서. 네 번째 층은 모델링하지 않음 |
| Fuji Eterna 500T / Vivid / 250D | FUJIFILM Motion Picture Film Manual 8573 / 8543(Vivid 160) / 8563, 500T 분광 감도는 ETERNA 500 브로슈어 KB-501E(다음 버전에서 추가) | 매뉴얼에는 감광곡선만 있음: Vivid·250D의 분광 감도는 Vision3 5219 / 5207, 염료 모양은 셋 다 5219에서 빌림(추정) |
| Fuji Acros 100, Kodak Double-X 5222 | AF3-0258E(Acros II), H-1-5222(다음 버전에서 추가) | 이미지 차트. D-76 20°C 7분 / D-96 6½분. Acros II 분광 감도는 5400K 스펙트로그램에서 광원을 나눔 |
| (프린트) Kodak Vision 2383 | H-61B, 2383 데이터시트 | END 곡선, 이미지 차트에서 분광 감도·염료 |
| (프린트) Fujifilm Eterna-CP 3513DI | Fujifilm 영화 필름 매뉴얼(사용자 제공 PDF) | Status A 곡선만 있음: 절대 노광 축이 없고 G·B 1.0 log H 이동을 되돌림(가정), 분광 감도·염료는 2383에서 빌림(추정) |
| (인화지) Kodak Endura Premier | E-4070(사용자 제공 PDF) | PDF 벡터, Status A 반사 농도, D50 관찰, 확대기 3200K로 인화 농도 계산 |

- **색 섞임**: ColorChecker 24색을 스톡의 기준 광원(T: 3200K, D: D55) 아래에서 데이터시트 분광 감도로 노광한 값에 맞춘 3x3 행렬(행 합 1, 무채색 유지). 평균 오차 0.03~0.09스톱.
- **층간 효과**: 데이터시트는 무채색 노광만 차트로 내므로, 분광 겹침으로 빠지는 채도(약 30%)를 되찾는 세기를 스톡마다 추정해 넣었습니다(무채색은 그대로). 다음 버전부터는 각 층의 현상 농도를 따르는 억제(DIR)로 계산해 중간톤에서 강하고 토와 숄더에서 약하며, 억제제가 퍼지는 거리(DIR Diffusion)가 있습니다. 층 사이 억제 비율은 공개된 값이 없어 같게 두었습니다. DIR Couplers는 여기에 더해집니다.
- **프린트 보정**: 마스크가 상쇄하지 못하는 네거티브 염료의 불필요 흡수(노랑 염료 → 초록·빨강 인화 대역, 마젠타 → 빨강)를 3x3 행렬로 넣었습니다.
- **2383 → 화면**: 염료 분광 농도를 D65·CIE 1931로 정확히 계산한 결과에 맞춘 두 3x3 행렬(평균 CIEDE2000 0.83).
- 데이터시트를 받지 못했거나 읽을 수 없는 스톡: Harman Phoenix 200(시트 없음), Kentmere 400(시트에 곡선 없음), Fomapan 400(곡선이 채운 윤곽선), Fuji C200·Pro 160NS·Astia·Neopan 400·Reala 100·Reala Ace·Classic Neg, Kodak ColorPlus·Pro Image·Gold 100·Plus-X·P3200·Kodachrome. 이 스톡들은 프리셋 값을 씁니다. PDF를 `tools/filmdata/sources.py`에 추가하면 같은 방법으로 넣을 수 있습니다.

### 정확도 한계

데이터시트 곡선은 표준 노광·현상 조건의 대표값이고, 벡터 차트는 차트 범위의 약 1%, 이미지 차트는 약 1픽셀 정밀도로 읽었습니다. 색 섞임·프린트 보정·화면 변환은 행렬 근사이고 층간 효과 강도는 추정값입니다. 할레이션과 그레인은 여전히 프리셋 값입니다. 데이터시트가 없는 스톡은 기존 룩 기반 근사 프로파일이며, 실제 필름과 같은 재현을 보장하려면 실제 네거티브·프린트의 측정 스캔이 필요합니다.

### GPU 구현

CPU와 GPU는 동일한 농도 수식과 프로파일 변환식을 사용합니다. GPU 커널은 공통 OpenCL C 소스에서 CUDA 및 Metal 코드로 변환되며 OpenCL 경로도 같은 소스를 실행합니다. 테스트의 CPU/GPU 비교는 에뮬레이션 장치 기반이므로 실제 RTX GPU, OpenCL 장치, Apple Silicon Metal 장치와 Resolve 호스트 버퍼에서의 최종 검증은 각 플랫폼 빌드에서 수행해야 합니다.
