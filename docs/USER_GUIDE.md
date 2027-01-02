# CoGem Pro 1.5.0.1 사용자 설명서

CoGem Pro는 DaVinci Resolve에서 카메라 영상을 필름으로 찍은 것처럼 바꾸는 플러그인(OpenFX)입니다. 필름의 색과 톤, 밝은 곳의 붉은 번짐(할레이션), 입자(그레인)를 한 노드에서 입힙니다.

**처음이라면 1부만 읽으면 됩니다.** 플러그인을 넣고 **Source**, **Output**, **Look** 세 가지만 맞추면 결과가 나옵니다. 2부는 필요한 항목을 찾아보는 용도입니다.

## 목차

**1부. 처음 시작하기**

1. [설치와 제거](#1-설치와-제거)
2. [빠른 시작](#2-빠른-시작)
3. [룩 고르기](#3-룩-고르기)
4. [내 영상에 맞게 다듬기](#4-내-영상에-맞게-다듬기)
5. [문제 해결](#5-문제-해결)

**2부. 모든 기능**

6. [화면 구성](#6-화면-구성)
7. [Mode: 처리 방식](#7-mode-처리-방식)
8. [Look 프리셋](#8-look-프리셋)
9. [Negative: 필름 엔진과 스톡](#9-negative-필름-엔진과-스톡)
10. [Physical Film Engine](#10-physical-film-engine)
11. [Halation, Aura, Bloom](#11-halation-aura-bloom)
12. [Grain과 Dust](#12-grain과-dust)
13. [Weave & Breath, Acutance](#13-weave--breath-acutance)
14. [Lab과 Print (Look-based 엔진)](#14-lab과-print-look-based-엔진)
15. [Camcorder](#15-camcorder)
16. [Display와 LUT Generator](#16-display와-lut-generator)
17. [Source 색공간 목록](#17-source-색공간-목록)
18. [키프레임과 저장된 프로젝트](#18-키프레임과-저장된-프로젝트)
19. [알아 두면 좋은 점과 면책](#19-알아-두면-좋은-점과-면책)

---

# 1부. 처음 시작하기

## 1. 설치와 제거

| 운영체제 | 설치 | 설치 위치 |
|---|---|---|
| Windows | `CoGemPro-Setup-1.5.0.1.exe` 실행 | `C:\Program Files\Common Files\OFX\Plugins\CoGemPro.ofx.bundle` |
| macOS | `CoGemPro-1.5.0.1.pkg` 실행 | `/Library/OFX/Plugins/CoGemPro.ofx.bundle` |
| Linux | `sudo dpkg -i cogem-pro_1.5.0.1_amd64.deb` | `/usr/OFX/Plugins/CoGemPro.ofx.bundle` |

- 설치한 뒤에는 **Resolve를 다시 시작**합니다.
- **제거**: Windows는 설정 > 앱에서 제거합니다. macOS와 Linux는 위 위치에 있는 `CoGemPro.ofx.bundle` 폴더를 지웁니다.
- 서명하지 않은 설치 파일이면 Windows SmartScreen이나 macOS Gatekeeper 경고가 뜰 수 있습니다.
- 예전 이름(OpenFilm Emulator)으로 설치했던 플러그인은 따로 지워야 합니다. 예전 이름으로 저장한 노드는 CoGem Pro에 연결되지 않으므로 다시 적용해야 합니다.

## 2. 빠른 시작

### ① 플러그인을 노드에 넣기
Color 페이지 오른쪽 위의 **Effects**를 열고, OpenFX 목록에서 **CoGem Pro**를 찾아 빈 노드에 끌어다 놓습니다. 그 노드를 선택하면 Effects의 **Settings** 탭에 CoGem Pro의 항목이 나옵니다. 처음 넣으면 Vision3 500T 룩이 이미 적용되어 있습니다.

### ② Source와 Output 맞추기
가장 중요한 단계입니다. **Source**는 이 노드에 들어오는 영상의 색공간이고, **Output**(Display 그룹)은 내보낼 화면의 색공간입니다. 내 상황에 맞는 줄을 고르세요.

| 내 영상 | Source | Output |
|---|---|---|
| 카메라 로그 원본을 변환 없이 바로 넣음 | 카메라의 로그 이름. 예: `Sony S-Log3 / S-Gamut3.Cine`, `Apple Log / Rec.2020` (17장) | `Rec.709` |
| 이미 색이 보이는 일반 영상(휴대폰, 유튜브용 영상 등) | `Rec.709 Gamma 2.4 / Rec.709` | `Rec.709` |
| 앞 노드에서 Color Space Transform으로 DaVinci Wide Gamut / Intermediate로 바꿈 | `DaVinci Intermediate / DaVinci Wide Gamut` (기본값) | `Rec.709` |

- CoGem Pro는 **Output 색공간으로 완성된 화면**을 내보냅니다. 뒤에 Rec.709로 바꾸는 Color Space Transform이나 LUT가 또 있으면 색이 두 번 변환되니 끄세요.
- 프로젝트 설정 > Color Management의 Color science는 **DaVinci YRGB**일 때 가장 간단합니다. **DaVinci YRGB Color Managed**에서 DaVinci Wide Gamut으로 작업하면 Resolve가 플러그인 뒤에서 출력 변환을 한 번 더 하므로 대비와 색이 틀어집니다. 이미 그레이딩한 프로젝트에서 이 설정을 바꾸면 모든 클립의 색이 달라지니, 새 프로젝트에서 바꾸세요.
- 카메라의 로그 이름을 모르면 카메라의 픽처 프로파일 설정이나 Resolve Media 페이지의 Metadata에서 확인합니다.

### ③ Look 고르기
**Look** 메뉴에서 고르거나 `Next Look >` 버튼을 눌러 하나씩 넘겨 봅니다. 어떤 룩이 어떤 느낌인지는 3장에 그림으로 있습니다.

여기까지면 완성입니다. 노드를 선택하고 `Ctrl+D`(macOS는 `Cmd+D`)를 누르면 노드가 꺼졌다 켜지므로 적용 전과 후를 비교할 수 있습니다.

## 3. 룩 고르기

![원본과 룩 23개](images/looks.jpg)

*같은 사진에 룩만 바꾼 결과입니다. 왼쪽 위가 원본입니다. 입자는 이 크기에서 잘 보이지 않으니 실제 화면에서 확인하세요.*

| 원하는 느낌 | 먼저 써 볼 룩 |
|---|---|
| 영화 같은 화면 | Vision3 500T, Eterna 500T |
| 자연스러운 인물 | Portra 400 |
| 밤거리, 네온, 조명이 많은 장면 | Cinestill 800T, Neon Dusk |
| 진한 풍경 | Velvia 50 |
| 흑백 | HP5 Plus 400. 더 거친 입자는 Tri-X 400, Double-X 5222 |
| 옛날 홈무비 | 8mm, 16mm |
| 햇빛에 바랜 사진 | Sun-Faded |
| 골든아워의 따뜻한 빛 | Golden Haze |
| 차갑고 또렷한 화면 | Cold Steel |
| 거칠고 무거운 화면 | Silver Ash |
| 밝고 부드러운 파스텔 | Pastel Pop, Mint Pastel |
| 필름 느낌은 약하게, 깨끗하게 | Clean, Clean White |

룩은 마음 놓고 넘겨 봐도 됩니다. 새 룩을 고르면 이전 룩이 바꿔 둔 값은 정리되고, 직접 바꾼 값 중 새 룩이 정하지 않는 것은 그대로 남습니다(8장).

## 4. 내 영상에 맞게 다듬기

룩을 고른 다음 아래 항목만 만져도 대부분 해결됩니다. 값은 처음 시도해 볼 만한 정도입니다.

| 이렇게 하고 싶으면 | 여는 그룹 | 항목 |
|---|---|---|
| 밝게 / 어둡게 | Camera | **Exposure** +0.5 / -0.5 |
| 따뜻하게 / 차갑게 | Camera | **Temp (K)** +500 / -500 |
| 대비를 부드럽게 / 강하게 | Physical Film Engine | **Print Contrast** 0.85 / 1.15 |
| 색을 진하게 | Physical Film Engine | **DIR Couplers** 0.5 |
| 색을 빼고 검정을 깊게 | Physical Film Engine | **Print Bleach Bypass** 0.4 |
| 입자를 줄이기 / 없애기 | Grain | **Strength** 0.5 / **Enabled** 끄기 |
| 입자를 더 굵게 | Grain | **Gauge** 16mm 또는 8mm |
| 붉은 번짐을 줄이기 / 강하게 | Halation | **Strength** 0.5 / 2. 더 강하게는 Aura & Remjet > **Remjet** No Remjet |
| 몽환적인 빛 번짐 | Bloom | **Enable** 켜기 |
| 필름 특유의 화면 흔들림 | Weave & Breath | **Weave** 35mm 또는 16mm |
| 먼지와 흠집 | Grain > Dust, Film Damage | Dust **Enabled** 켜기, **Scratches** Light |

![할레이션과 그레인 비교](images/halation-grain.jpg)

*위: 할레이션 끔, Strength 1, Strength 2, No Remjet. 아래: 그레인 Gauge 65mm, 35mm, 16mm, 8mm. 화면 일부를 확대한 것입니다.*

**처음에는 그대로 두어도 되는 것**

- **Mode**는 Full, **Film Engine**은 Physical density로 둡니다.
- **Print** 그룹 전체와 **Lab** 그룹 대부분은 회색으로 꺼져 있습니다. 이전 방식인 Look-based 엔진용이라 정상입니다.
- 항목을 많이 바꿔 처음 상태로 돌아가고 싶으면, 효과를 초기화한 뒤 Look에서 **Vision3 500T**를 고르고 Source를 다시 맞춥니다.

## 5. 문제 해결

| 증상 | 확인할 것 |
|---|---|
| 색이나 밝기가 크게 어긋남, 할레이션이 안 보이거나 너무 강함 | **Source**가 영상과 맞는지, **Output**이 타임라인과 맞는지 |
| Print 노드의 결과가 이상함 | 앞 노드가 **Negative** 모드인지, 두 노드의 Stock이 같은지 |
| 화면에 가로줄이나 이상한 무늬 | **Use GPU**를 끄고 다시 확인합니다. 사라지면 GPU 경로 문제이니 로그와 함께 알려 주세요 |
| 색이 두 번 입힌 것처럼 진하거나 뿌옇고 대비가 이상함 | 뒤에 Rec.709로 바꾸는 Color Space Transform이나 LUT가 또 있는지, 프로젝트가 **DaVinci YRGB Color Managed**인지(2장) |
| Print나 Lab 항목이 회색이라 움직이지 않음 | 정상입니다. Look-based 엔진에서만 쓰는 항목입니다(14장) |
| 재생이 느림 | Use GPU가 켜져 있는지 확인합니다. CPU 처리는 렌더용으로 생각하세요. 4K는 메모리를 많이 씁니다 |
| 플러그인이 목록에 없음 | Resolve를 다시 시작합니다. 예전 OpenFilm Emulator가 남아 있으면 지웁니다 |

- GPU 로그: Windows `%TEMP%\CoGemPro_gpu.log`, macOS / Linux `/tmp/CoGemPro_gpu.log`. 어떤 GPU 백엔드를 썼는지, 시작할 때의 자체 테스트가 통과했는지가 적힙니다.
- NVIDIA GPU는 드라이버 527.41(Windows) / 525.60(Linux) 이상을 권장합니다.

---

# 2부. 모든 기능

## 6. 화면 구성

맨 위에 기본 항목이 있고, 그 아래 그룹이 다음 순서로 이어집니다. 모든 그룹은 처음에 접혀 있습니다.

**Camera → Negative → Physical Film Engine → Halation → Bloom → Grain → Weave & Breath → Lab → Acutance → Print → Camcorder → Display → LUT Generator**

### 맨 위 항목

| 이름 | 기본값 | 설명 |
|---|---|---|
| Mode | Full | 처리 방식(7장). |
| Source | DaVinci Intermediate / DaVinci Wide Gamut | 입력 영상의 감마와 색공간. 메뉴는 알파벳 순입니다(17장). **Print** 모드에서는 숨겨지고, **Halation & Grain Only** 모드에서는 비활성화됩니다. |
| Use GPU | 켜짐 | GPU(CUDA / OpenCL / Metal)로 처리합니다. GPU에 문제가 있으면 자동으로 CPU로 처리합니다. |
| Look | Vision3 500T(새로 넣을 때) | 룩 프리셋(8장). |
| < Previous Look / Next Look > | - | 룩을 하나씩 넘기며 바로 적용합니다. |

### Camera
필름에 들어가기 전의 노출과 색입니다.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Exposure | -4 ~ 4 | 0 | 필름에 들어가는 빛의 양(스톱). +는 밝게. |
| Temp (K) | -2000 ~ 2000 | 0 | 색온도 보정. +는 따뜻하게, -는 차갑게. |
| Tint | -100 ~ 100 | 0 | +는 마젠타, -는 초록 쪽. |

## 7. Mode: 처리 방식

| Mode | 동작 |
|---|---|
| **Full** | 카메라 → 네거티브 → 현상 → 프린트 → 디스플레이까지 한 노드에서 처리합니다. 일반적으로 이 모드를 씁니다. |
| **Negative** | 프린트 전까지만 처리하고, 네거티브를 스캔한 영상을 DaVinci Intermediate 감마로 내보냅니다. |
| **Print** | Negative 모드의 출력을 받아 프린트와 디스플레이만 처리합니다. 입력은 항상 DaVinci Intermediate로 읽으므로 **Source 메뉴가 보이지 않습니다.** |
| **Halation & Grain Only** | 색은 건드리지 않고 할레이션, 아우라, 그레인, 먼지, 블룸, 위브, 브리딩, 아큐턴스만 입힙니다. |
| **Camcorder** | 필름 처리 없이 영상을 Hi8, MiniDV, VHS-C, HDV 캠코더 느낌으로 바꿉니다(15장). |

**두 노드 작업(Negative → Print)**
노드 1을 **Negative**, 노드 2를 **Print**로 두고, 그 사이에 다른 노드로 그레이딩할 수 있습니다. 그레이딩을 하지 않으면 두 노드의 결과는 Full 한 노드와 같습니다. 그레인, 할레이션, 현상 설정은 노드 1에서 적용되고, 프린트 설정은 노드 2에서 적용됩니다. 노드 2는 노드 1의 출력 감마를 그대로 받으므로 Source를 따로 맞출 필요가 없습니다. 두 노드의 Negative Stock은 같게 두세요. Print 모드도 스톡의 회색 기준으로 스캔을 되돌리기 때문입니다.

**Halation & Grain Only**
입력을 Rec.709(감마 2.4)로 보고 처리한 뒤 Rec.709로 내보냅니다. 로그 영상에 쓰려면 Rec.709로 변환한 뒤(예: Color Space Transform 노드 뒤)에 두세요. 효과를 모두 끄면 출력이 입력과 같습니다.

## 8. Look 프리셋

Look 메뉴에서 룩을 고르면 그 룩의 값이 각 항목에 바로 기록됩니다. 그 뒤로는 어떤 항목이든 자유롭게 다듬을 수 있습니다.

- **새로 넣은 플러그인은 Vision3 500T 룩**으로 시작합니다. 이 설명서 표의 기본값은 Resolve에서 효과를 초기화(Reset)했을 때의 값입니다. 초기화하면 Look은 Custom, Stock은 Neutral이 되므로, 처음 상태로 되돌리려면 초기화한 뒤 Look에서 Vision3 500T를 다시 고르세요.
- **움직임과 손상 효과는 모든 룩에서 꺼져 있습니다.** 룩을 고르면 Weave, Breath, Dust, Hair, Scratches가 꺼집니다. 필요하면 룩을 고른 뒤에 켜세요(12장, 13장).
- **룩을 바꾸면 이전 룩의 값은 남지 않습니다.** 이전 룩이 정했지만 새 룩은 정하지 않는 항목(예: 오리지널 룩의 노출, 색온도, 블룸)은 기본값으로 돌아갑니다. 그 항목을 직접 바꿔 두었다면 바꾼 값을 그대로 둡니다.
- 할레이션, 그레인, 노출 같은 항목을 바꿔도 **룩 이름은 유지됩니다.**
- **Negative의 Stock을 바꾸면** 그 룩이 아니게 되므로 Look 메뉴가 **Custom**으로 바뀝니다. 다른 값은 그대로 남습니다.
- **Custom**은 값을 바꾸지 않는 상태이고, `< Previous Look` / `Next Look >` 버튼으로 넘길 때 건너뜁니다.
- 키프레임이 걸린 슬라이더는 룩이 건드리지 않습니다.
- 모든 룩은 **Physical density** 엔진으로 동작합니다.

### 필름 룩 15개
스톡, 할레이션, 그레인을 정합니다. 직접 바꿔 둔 노출이나 색온도 같은 나머지 항목은 그대로 둡니다.

| Look | 내용 |
|---|---|
| Clean | 65mm의 곱은 입자와 약한 번짐. 깨끗한 상업 영상 |
| Ideal 35mm | Neutral 스톡, 35mm 그레인과 중간 세기의 할레이션 |
| Full 35mm | Warm 스톡, 35mm 그레인과 할레이션 |
| 16mm | Warm 스톡, 16mm의 굵은 그레인과 번짐 |
| 8mm | Vintage 스톡, 8mm의 매우 굵은 그레인과 아우라 |
| Portra 400 | Kodak Portra 400 |
| Vision3 500T | Kodak Vision3 500T 영화 필름. 새로 넣었을 때의 룩 |
| Velvia 50 | Fuji Velvia 50, 채도가 높은 슬라이드 느낌 |
| Cinestill 800T | 강한 붉은 할레이션 |
| Tri-X 400 | Kodak Tri-X 400 흑백, 16mm 입자 |
| Eterna 500T | Fuji Eterna 500T 영화 필름 |
| HP5 Plus 400 | Ilford HP5 Plus 400 흑백 |
| Double-X 5222 | Kodak Double-X 흑백, 16mm 입자 |
| Agfa Vista 200 | Agfa Vista 200 |
| Full Frame 35 | 풀프레임 35mm의 곱고 약한 입자와 번짐 |

### 오리지널 룩 8개
특정 필름을 흉내 내지 않은 룩입니다. 색, 글로우, 그레인, 프린트를 모두 직접 정합니다. 그래서 이 룩을 고르면 직접 바꿔 둔 노출과 색온도도 룩의 값으로 바뀝니다.

| Look | 느낌 |
|---|---|
| Neon Dusk | 밤의 도시. 청록 그림자와 마젠타 하이라이트, 분홍빛 할레이션과 넓은 블룸 |
| Sun-Faded | 햇빛에 바랜 인화본. 우윳빛 검정, 낮은 대비, 따뜻하고 차분한 색 |
| Silver Ash | 거의 흑백에 가까운 블리치 바이패스. 강한 대비와 굵은 그레인 |
| Golden Haze | 몽환적인 골든아워. 따뜻한 빛, 호박색 할레이션과 부드러운 글로우 |
| Cold Steel | 차갑고 깔끔한 룩. 빠진 색, 청록빛 그림자, 또렷한 대비 |
| Pastel Pop | 밝은 노출, 우윳빛 검정, 파스텔 색 |
| Clean White | 밝고 중립적인 흰색, 부드러운 대비, 그레인과 글로우가 거의 없음 |
| Mint Pastel | 밝은 저대비 파스텔, 그림자와 글로우에 살짝 도는 민트빛 |

## 9. Negative: 필름 엔진과 스톡

| 이름 | 기본값 | 설명 |
|---|---|---|
| Film Engine | Physical density | 필름을 계산하는 방식. 아래 설명 참고. 모든 룩도 Physical density를 씁니다. Halation & Grain Only와 Camcorder 모드에서는 쓰이지 않아 비활성화됩니다. |
| Stock | Kodak Vision3 500T(새로 넣을 때) | 필름 스톡(67종). 바꾸면 Look 메뉴가 Custom이 됩니다. |
| Gamut Comp | 0.5 | 선명한 색이 표현 범위를 넘을 때 부드럽게 눌러 줍니다(Look-based 엔진). |

### Film Engine

- **Physical density**: 필름처럼 노광량 → 네거티브 농도 → Kodak 2383 프린트 순서로 계산합니다. 제조사 데이터시트를 구한 42개 스톡은 실측 감광 곡선과 분광 감도를 씁니다. 나머지 스톡은 프리셋 값을 농도 모델로 바꿔 씁니다. 모든 룩이 이 엔진을 씁니다.
- **Look-based**: 이전 버전(1.4.1까지의 기본값)의 스타일 기반 처리입니다. Lab과 Print 그룹의 항목(14장)이 이 엔진에서 쓰입니다.

### Stock 메뉴 순서
맨 앞의 기본 스타일 7개(**Neutral, Warm, Vivid, Vintage, Cross-Process, Bleach Bypass, B&W**)는 그대로 두고, 나머지는 이름의 알파벳 순서입니다. 숫자는 크기 순서라서 `Vision3 50D → 200T → 250D → 500T`처럼 나옵니다.

| 제조사 | 스톡 |
|---|---|
| Agfa | APX 100, APX 400, Optima 200, Precisa CT100, Vista 200, Vista 400 |
| Cinestill | 50D, 400D, 800T |
| Fomapan | 400 |
| Fuji | Acros 100, Astia 100F, C200, Classic Neg, Eterna 250D, Eterna 500T, Eterna Vivid, Neopan 400, Pro 160NS, Pro 400H, Provia 100F, Reala 100, Reala Ace, Superia 400, Velvia 50, Velvia 100 |
| Harman | Phoenix 200 |
| Ilford | Delta 100, Delta 400, Delta 3200, FP4 Plus 125, HP5 Plus 400, Ortho Plus 80, Pan F Plus 50, XP2 Super 400 |
| Kentmere | 400 |
| Kodak | ColorPlus 200, Double-X 5222, Ektachrome E100, Ektar 100, Gold 100, Gold 200, Kodachrome 64, Plus-X 125, Portra 160, Portra 400, Portra 800, Pro Image 100, T-Max 100, T-Max 400, T-Max P3200, Tri-X 400, Ultramax 400, Vision3 50D, Vision3 200T, Vision3 250D, Vision3 500T |
| Lomography | Color 800, Metropolis |
| Rollei | Retro 400S |

### 데이터시트 실측 스톡(Physical density 엔진)
Kodak Vision3 50D / 200T / 250D / 500T, Cinestill 50D / 400D / 800T(Vision3 기반), Kodak Portra 160 / 400 / 800, Ektar 100, Gold 200, Ultramax 400, Tri-X 400, T-Max 100, T-Max 400, Ilford HP5 Plus 400, FP4 Plus 125, Pan F Plus 50, Delta 100, Delta 400, Delta 3200, XP2 Super 400, Ortho Plus 80, Fomapan 400, Kodak T-Max P3200, Fuji Superia 400, Pro 400H, Pro 160NS, C200, Reala 100, Neopan 400, Acros 100(Acros II 시트), Eterna 500T / Vivid / 250D(Vivid·250D는 분광 감도를 Vision3에서 빌림), Fuji Velvia 50 / 100, Provia 100F, Astia 100F, Kodak Ektachrome E100(리버설: 프린트 없이 슬라이드 그대로), Kodak Double-X 5222.

### 특징이 뚜렷한 스톡
| 스톡 | 특징 |
|---|---|
| Bleach Bypass | 현상에서 표백을 건너뛴 느낌. 빠진 색과 높은 대비. 그레인도 은 입자 그레인으로 바뀝니다(12장) |
| Cinestill 50D / 400D / 800T | 렘젯이 없는 영화 필름이라 붉은 할레이션이 강함 |
| Harman Phoenix 200 | 높은 대비와 주황 기운, 굵은 그레인, 매우 강한 할레이션 |
| Fuji Reala Ace / Classic Neg | 후지 디지털 카메라의 필름 시뮬레이션을 참고한 색 |
| Ilford Ortho Plus 80 | 빨강에 거의 반응하지 않아 빨간 물체와 입술이 어둡게 나옴 |
| Rollei Retro 400S | 빨강 감도가 높아 피부는 밝고 파란 하늘은 어두움 |
| Kodak Kodachrome 64 | 높은 대비, 진한 빨강과 따뜻한 톤 |

스톡마다 그레인과 할레이션의 기본 세기가 다릅니다. Grain과 Halation의 Strength는 그 위에 곱해집니다.

## 10. Physical Film Engine

Film Engine이 **Physical density**일 때 쓰는 항목입니다. 네거티브 쪽 항목은 Full과 Negative 모드에서, 프린트 쪽 항목은 Full과 Print 모드에서 켜집니다.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Print / Scan | 메뉴 | Kodak 2383 print | **Kodak 2383 print**: 영화관 프린트 필름(데이터시트 곡선)으로 인화합니다. **Neutral positive scan**: 프린트 없이 네거티브를 반전한 부드러운 스캔입니다. **Linear**: 같은 스캔을 장면 기준 선형값으로 내보냅니다(이후 직접 출력 변환을 걸 때). **Cineon Film Log**: 네거티브 농도를 Cineon 로그로 내보냅니다(Resolve에서 Cineon → 원하는 출력으로 변환). **Fujifilm 3513DI print**: 후지 프린트 필름. **Kodak Endura Premier paper**: 사진 인화지. |
| Exposure Offset (stops) | -5 ~ 5 | 0 | 네거티브 노출. |
| Negative Contrast | 0.5 ~ 1.5 | 1 | 네거티브 대비. |
| Printer Exposure (stops) | -3 ~ 3 | 0 | 프린트 노출. +면 프린터 빛이 많아져 화면이 어두워집니다. |
| Print Contrast | 0.5 ~ 1.5 | 1 | 프린트 대비. 프린트 필름과 인화지(2383, 3513DI, Endura)에서만 켜집니다. |
| Film Sharpness (MTF) | Off / Datasheet | Datasheet | 데이터시트의 MTF 차트대로 층(R/G/B)별 광산란과 현상 인접 효과를 넣습니다. 필름 위 크기(µm)로 정해져 화면에서의 크기는 Grain Gauge를 따릅니다(8mm는 많이 부드럽고 65mm는 거의 그대로). 차트가 없는 스톡은 같은 계열 값을 빌려 씁니다(추정). |
| DIR Couplers | 0 ~ 1 | 0 | 층 사이의 현상 억제(인터이미지)를 스톡 고유 값에 더합니다(1에서 두 배). 무채색은 그대로 두고 색, 특히 중간톤의 채도를 올립니다. |
| DIR Diffusion (um) | 0 ~ 150 | 25 | 억제제가 필름 위에서 퍼지는 거리(µm, 화면 크기는 Grain Gauge를 따름). 넓은 색 면보다 가는 색 디테일이 층간 효과를 덜 받습니다. |
| Negative Bleach Bypass | 0 ~ 1 | 0 | 네거티브에 은을 남깁니다. 회색 밝기는 그대로, 대비는 올라가고 색은 빠집니다. |
| Print Preflash (%) | 0 ~ 10 | 0 | 프린트를 미리 약하게 노광합니다. 하이라이트가 부드럽게 눌립니다. |
| Print Bleach Bypass | 0 ~ 1 | 0 | 프린트에 은을 남깁니다. 검정이 깊어지고 대비가 오르며 색이 빠집니다. |

Physical density 엔진에서 함께 쓰이는 Lab 항목:

- **Push/Pull**: 증감 현상입니다. +1이면 같은 노출에서 화면이 밝아지고 대비가 오르며 포그가 조금 늘어납니다. 노출이 부족한 장면을 푸시로 살리는 실제 방식과 같습니다.
    - **Tri-X 400, T-Max 100, T-Max 400, T-Max P3200, Neopan 400, Fomapan 400, Portra 800**은 데이터시트의 현상 시간별 곡선을 따르므로 스톡마다 변화가 다릅니다. 나머지 스톡은 같은 공식을 씁니다.
    - Portra 800은 변화가 커서 +0.5부터 시도해 보세요. +로 올리면 중간보다 조금 어두운 톤에 약한 자주빛이 도는데, 데이터시트에 나타난 이 필름의 특성입니다.
- **Light Red / Green / Blue, Invert Lights**: 프린트(또는 스캔) 단계의 채널별 프린터 라이트입니다. 7포인트가 1스톱입니다.

## 11. Halation, Aura, Bloom

### Halation
밝은 부분의 바깥쪽 가장자리에 생기는 붉은 호박색 빛 번짐입니다. 빛이 필름 베이스에서 반사되어 생깁니다. 밝은 면 안쪽은 밝아지지 않고 가장자리 바깥에만 생깁니다.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Enabled | 켜짐/꺼짐 | 켜짐 | 할레이션 켜기/끄기. |
| Style | s8mm / s16mm / s35mm / ff35mm / 65mm | s35mm | 필름 포맷(s = Super). 포맷이 클수록 화면 대비 번짐이 작고 약합니다. |
| Radius | 0.25 ~ 4 | 1 | 번짐 반경 배율. |
| Strength | 0 ~ 2 | 1 | 번짐 세기. |
| Sharpness | -1 ~ 1 | 0 | +면 더 밝은 곳만, -면 덜 밝은 곳까지 번집니다. |
| Color > Saturation | 0 ~ 2 | 1 | 번짐 색의 채도. 0이면 흰색 번짐. |
| Color > Red / Green / Blue | 0 ~ 3 | 1 | 번짐 색의 밸런스. |
| Aura & Remjet > Remjet | 메뉴 | Standard | **No Remjet**은 할레이션 방지층이 없는 필름처럼 번짐이 훨씬 강하고 넓습니다. |
| Aura & Remjet > Aura Strength | 0 ~ 2 | 0 | 아주 넓고 옅은 빛 번짐(아우라). 기본은 꺼짐. |
| Aura & Remjet > Aura Size | 0.25 ~ 4 | 1 | 아우라 크기. |
| Aura & Remjet > Aura Green | 0 ~ 1 | 0.3 | 아우라의 초록 성분. |

### Bloom
할레이션보다 넓고 부드러운 중립색 글로우입니다. 기본은 꺼져 있습니다.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Enable | 켜짐/꺼짐 | 꺼짐 | 블룸 켜기/끄기. |
| Gauge | 8mm ~ 65mm | 35mm | 포맷별 반경과 세기. |
| Strength | 0 ~ 2 | 1 | 세기. |
| Radius | 0.25 ~ 4 | 1 | 반경 배율. |

## 12. Grain과 Dust

### Grain

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Enabled | 켜짐/꺼짐 | 켜짐 | 그레인 켜기/끄기. |
| Style | 50D / 250D / 500T | 250D | 그레인 종류. ISO가 높을수록 입자가 크고 셉니다. |
| Gauge | 8mm / 16mm / 35mm / ff35mm / 65mm | 35mm | 필름 포맷. 작을수록 입자가 크고 셉니다. Style과 따로 고릅니다. |
| Strength | 0 ~ 3 | 1 | 그레인 세기. |
| Size | 0.25 ~ 4 | 1 | 입자 크기 배율. |
| Saturation | 0 ~ 2 | 1 | 그레인의 색 양. 0은 흑백 입자, 2는 색 입자. |

Grain 아래에는 접힌 하위 그룹이 있습니다.

**Spatial Characteristics**

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Softness | -1 ~ 1 | 0 | +는 부드럽고 크게, -는 또렷하고 거칠게. |
| Roughness | -1 ~ 1 | 0 | +는 큰 입자 덩어리, -는 고운 질감. 그레인 양은 그대로입니다. |
| Streaks | 0 ~ 1 | 0 | 넓게 번진 얼룩 같은 입자 무늬. |
| Desqueeze | 1 ~ 2 | 1 | 입자를 세로로 늘립니다(아나모픽 영상용). |

**Tonal Distribution**

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Style | Simple / Smooth | Simple | Simple은 세 구간을 직선으로, Smooth는 부드러운 곡선으로 잇습니다. |
| Shadows / Midtones / Highlights | -1 ~ 1 | 0 | 어두운 부분, 중간 밝기, 밝은 부분의 그레인 양(0이 기본). |

**Channel Mix**: Red / Green / Blue, 0 ~ 3, 기본 1. 채널별 그레인 양.

**Granule Brightness**: Bright Granules / Dark Granules, -1 ~ 1, 기본 0. 밝은 쪽과 어두운 쪽 알갱이의 크기를 따로 줄이거나 키웁니다.

**Film Damage**: Hair, Scratches(Off / Light / Normal / Heavy)와 Damage Gauge(흠집의 포맷, 작을수록 흠집이 크고 자주 생김).

**Advanced**: Grain Model(Exposure / Density, 기본 Density), Automatic Time Offset, Time Offset. Grain Model은 Physical density 엔진에서만 쓰입니다. Density는 현상된 네거티브의 농도에 그레인을 넣으므로 노출과다 컬러 네거티브는 곱고, 일반 흑백 필름은 거칩니다. Exposure는 네거티브에 들어가기 전의 빛에 그레인을 넣는 이전 방식입니다.

**데이터시트 그레인**: Kodak Vision3 50D / 250D / 200T / 500T와 Cinestill 50D / 400D / 800T는 Density에서 Kodak 데이터시트의 그레인 측정값을 층(R/G/B)별로 따릅니다.

- **Style은 기본값 250D 그대로 두세요.** 이 스톡들은 기본값에서 이미 그 필름 고유의 그레인입니다. 500T 스톡에 Style 500T를 고르면 실제보다 약 1.45배 세집니다.
- 실제 필름처럼 파랑 그레인이 빨강과 초록보다 두세 배 큽니다. 파랑과 노랑 알갱이가 거슬리면 Channel Mix의 Blue나 Saturation을 내리세요.

**Style 메뉴가 바뀌는 경우**

- Stock이 **Bleach Bypass**이면 Style 메뉴가 **Bleach Bypass 10% ~ Full**(10% 단위)로 바뀝니다. 이때 50D / 250D / 500T 그레인은 나오지 않고 블리치 바이패스의 은 입자 그레인만 나옵니다.
- **Halation & Grain Only** 모드에서는 Style 메뉴에 50D / 250D / 500T와 Bleach Bypass 10% ~ Full이 함께 나옵니다.

**Bleach Bypass 그레인**: 퍼센트는 필름에 남긴 은의 비율입니다. 높을수록 입자가 세지고(Full에서 250D의 약 1.6배), 작고 날카로워지며, 색이 빠지고(Full은 거의 흑백), 밝은 부분에 은 입자가 더 붙습니다.

**그레인의 특징**

- 그레인을 넣어도 화면의 평균 밝기는 바뀌지 않습니다.
- 그림자에서는 입자 덩어리가 드러나고, 하이라이트에서는 더 곱습니다.
- 해상도가 달라도 화면 대비 입자 크기는 같습니다.

### Grain > Dust
먼지입니다. 프레임마다 위치가 바뀝니다. Enabled를 켜기 전에는 나머지가 회색으로 비활성화됩니다.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Enabled | 켜짐/꺼짐 | 꺼짐 | 먼지 켜기/끄기. |
| Style | Minimum ~ Very Heavy | Normal | 먼지의 양. |
| Strength | 0 ~ 2 | 1 | 먼지의 진하기. |
| Dark Dust Mix | 0 ~ 1 | 0 | 어두운 먼지의 비율. 0은 기본(25%), 1은 모두 어두운 먼지. |

## 13. Weave & Breath, Acutance

### Weave & Breath

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Weave | Off / 35mm / 16mm / 8mm / 65mm | Off | 필름이 게이트에서 미세하게 흔들리는 움직임. 가장자리가 보이지 않게 화면을 살짝 확대합니다. |
| Weave Strength | 0 ~ 2 | 1 | 흔들림 세기. |
| Breath | Off / 8mm / 16mm / 35mm / 65mm | Off | 프레임마다 노출과 색이 미세하게 달라지는 효과. 작은 포맷일수록 큽니다. |
| Breath Strength | 0 ~ 2 | 1 | 브리딩 세기. |

### Acutance
필름 특유의 선명도입니다.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Fine Detail | -1 ~ 1 | 0 | 세밀한 질감. +는 또렷하게, -는 부드럽게. |
| Fine Edge | 0 ~ 1 | 0.5 | 강한 윤곽 근처에서 과한 선명화를 막는 정도. |
| Fine Size | 0.5 ~ 4 | 1 | 세밀한 질감의 크기. |
| Coarse Detail | -1 ~ 1 | 0 | 큰 구조의 대비. |
| Coarse Edge | 0 ~ 1 | 0.5 | 큰 구조에서 과한 선명화를 막는 정도. |
| Coarse Size | 0.5 ~ 4 | 1 | 큰 구조의 크기. |

## 14. Lab과 Print (Look-based 엔진)

Film Engine이 **Look-based**일 때 쓰는 현상소와 프린트 단계입니다. Physical density 엔진에서는 Lab의 **Push/Pull**과 **Light Red / Green / Blue, Invert Lights**만 쓰입니다(10장).

### Lab

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Neutralize | 0 ~ 1 | 0 | 스톡이 만드는 색 치우침을 줄입니다. |
| Richness | -1 ~ 1 | 0 | 색의 풍부함. |
| Vibrance | -1 ~ 1 | 0 | 채도가 낮은 색을 주로 조절하는 스마트 채도. |
| Color Density | -1 ~ 1 | 0 | 색의 농도. |
| Contrast | -1 ~ 1 | 0 | 대비. |
| Push/Pull | -2 ~ 2 | 0 | 증감 현상(스톱). |
| De-Fog | 0 ~ 1 | 0 | 검정을 들어 올려 안개 낀 느낌을 줍니다. |
| Split Amount | 0 ~ 1 | 0 | 스플릿 톤의 세기. 그림자와 하이라이트에 서로 반대되는 색을 넣습니다. |
| Split Hue | 0 ~ 360 | 200 | 스플릿 톤의 색. 200이면 청록 그림자와 주황 하이라이트. |
| Split Highs / Split Shadows | 0 ~ 2 | 1 | 하이라이트와 그림자에 넣는 양. |
| Split Pivot | -3 ~ 3 | 0 | 그림자와 하이라이트를 나누는 밝기(스톱). |
| Split Deadzone | 0 ~ 3 | 0.5 | 나누는 밝기 주변에서 색을 넣지 않는 폭(스톱). |
| Invert Lights | 켜짐/꺼짐 | 켜짐 | 켜면 Light 값이 +일 때 그 색이 밝아집니다. |
| Light Red / Green / Blue | -25 ~ 25 | 0 | 프린터 라이트(7포인트 = 1스톱). |

### Print

| 이름 | 기본값 | 설명 |
|---|---|---|
| System | Kodak 2383 | Cinema(영화 프린트) / Telecine(텔레시네) / Linear(프린트 없는 선형) / Cineon Film Log / Kodak 2383 Print Film / Fujifilm 3513DI Print Film / Kodak Endura Premier Paper. 룩을 고르면 Cinema가 됩니다. 뒤의 다섯 개를 고르면 Style과 곡선 항목은 쓰이지 않습니다. |
| Style | Standard | Full(가장 강한 대비) / Standard / Extended(부드러운 양 끝) / Custom. |
| Tone Curve, Color, Neutral Bal, Black Point | -0.3, 0.35, 0.2, 0.7 | Style이 Custom일 때 쓰는 값. |
| Rolloff, Print Color, Tele Black | 0.5, 0, 0.3 | System이 Telecine일 때 쓰는 값. |

## 15. Camcorder

Mode가 **Camcorder**일 때만 켜집니다. 화면을 그 기기의 실제 해상도(Hi8 / MiniDV / VHS-C는 720 x 480, HDV는 1440 x 1080)로 다시 만든 뒤 센서, 테이프, 압축을 차례로 거쳐 프레임 크기로 확대합니다. 4K 타임라인에서도 픽셀, 노이즈, 압축 블록의 크기가 기기 그대로입니다.

![캠코더 스타일과 JPEG Damage 비교](images/camcorder.jpg)

대부분의 슬라이더는 고른 Style에 곱하는 배율이라 1이 그 기기의 기본 모양입니다. Highlight Clip, Interlace, JPEG Damage, Broken Blocks는 배율이 아니라 양입니다.

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Style | Hi8 / MiniDV / VHS-C / HDV | MiniDV | 캠코더 종류. |
| Gamma | Video / Natural | Video | **Video**는 중간 톤이 조금 어둡고 대비가 강한 비디오 커브, **Natural**은 원본 톤을 유지합니다. |
| Softness | 0 ~ 2 | 1 | 기기 해상도 안에서의 흐림. 0이어도 기기의 픽셀 수보다 선명해지지 않습니다. |
| Detail | 0 ~ 2 | 1 | 윤곽 강조(경계의 밝고 어두운 테두리). 테두리의 세기에는 한계가 있고 약한 노이즈는 강조하지 않습니다. |
| Chroma Bleed | 0 ~ 2 | 1 | 색 번짐과 색 밀림(주로 가로, 오른쪽). |
| Noise | 0 ~ 3 | 1 | 비디오 노이즈. 어두운 곳일수록 강하고, 테이프 기기는 가로 줄 모양이 섞입니다. |
| Saturation | 0 ~ 2 | 1 | 채도. 아주 어두운 곳과 하얗게 날아간 곳은 기기처럼 색이 옅어집니다. |
| Highlight Clip | 0 ~ 1 | 0.5 | 하이라이트 압축. 0에 가까우면 밝은 곳이 바로 하얗게 잘리고, 1에 가까우면 일찍부터 눌립니다. |
| Black Lift | 0 ~ 3 | 1 | 검정이 들뜨는 정도. |
| Interlace | 0 ~ 1 | 0.5 | 한 필드를 두 번 보여 주는 정도. 사선이 계단처럼 깨지고 세로 해상도가 줄어듭니다. |
| CCD Smear | 0 ~ 3 | 1 | 밝은 조명 위아래로 생기는 세로 빛줄기. |
| Tape Wear | 0 ~ 4 | 1 | Hi8 / VHS-C는 가로줄 흔들림, 화면 맨 아래의 깨진 줄, 짧은 흰 줄(드롭아웃). MiniDV / HDV는 가끔 어긋나는 블록. |

### JPEG Damage

| 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|
| Compression | 0 ~ 3 | 1 | 기기 자체의 압축(MiniDV는 DV, HDV는 MPEG-2). Hi8과 VHS-C는 아날로그라 효과가 없습니다. |
| JPEG Damage | 0 ~ 1 | 0 | JPEG를 낮은 품질로 저장한 손상. 8픽셀 블록, 윤곽 주변의 잔물결, 뭉개진 색. 0.2 ~ 0.4는 오래된 디지털 영상 정도, 0.6 이상은 확실히 깨진 느낌입니다. |
| Broken Blocks | 0 ~ 1 | 0 | 파일이 손상된 것처럼 블록이 줄지어 어긋나고 색이 틀어집니다. 3프레임마다 위치가 바뀝니다. |

모든 Style에 쓸 수 있습니다. VHS-C에 JPEG Damage를 더하면 테이프를 낮은 화질로 디지털 변환한 느낌이 납니다.

| Style | 특징 |
|---|---|
| Hi8 | 부드러운 아날로그 SD, 넓은 색 번짐, 약한 줄 흔들림 |
| MiniDV | 선명한 디지털 SD, 강한 윤곽 강조, 가로 색 번짐, DV 압축 자국 |
| VHS-C | 가장 흐리고 색 번짐과 노이즈가 큼, 줄 흔들림과 드롭아웃, 검정이 많이 들뜸 |
| HDV | 초기 HD, 해상도가 높고 노이즈가 적음, MPEG-2 압축 자국 |

화면 비율과 프레임 레이트는 바꾸지 않습니다. 4:3 화면이 필요하면 Resolve의 타임라인 설정에서 처리하세요. 앞뒤 프레임을 참조하지 않으므로 빠른 움직임에서 생기는 빗살 무늬(콤 현상)는 만들지 않습니다.

## 16. Display와 LUT Generator

### Display

| 이름 | 기본값 | 설명 |
|---|---|---|
| Output | Rec.709 | 출력 색공간: Rec.709(감마 2.4) / sRGB / P3-D65(감마 2.6) / Rec.2020 PQ. 타임라인의 출력과 맞추세요. Print / Scan이 Cineon Film Log이면 쓰이지 않습니다. |
| HDR Unroll | 0 | Rec.2020 PQ 출력에서 하이라이트를 펼칩니다(HDR 전용). |

### LUT Generator
지금 설정의 **색 처리 부분**을 3D LUT(.cube)로 저장합니다.

1. **LUT Size**를 고릅니다: 17(빠름) / 33(표준) / 65(정밀).
2. **Save To**에 파일 경로를 적습니다. 비워 두면 문서 폴더(없으면 홈 폴더)에 `CoGemPro_<룩 이름>_<크기>.cube`로 저장합니다.
3. **Generate LUT**를 누르면 저장하고, **Result**에 저장 위치나 오류를 보여 줍니다.

- **LUT에 들어가는 것**: Camera, Negative(스톡과 필름 엔진), Lab, Print, Display. 입력은 Source 색공간, 출력은 Display 색공간 기준입니다.
- **들어가지 않는 것**: 할레이션, 아우라, 블룸, 그레인, 먼지, 흠집, 위브, 브리딩, 아큐턴스. 주변 픽셀이나 프레임에 따라 달라지는 효과라 LUT로 만들 수 없습니다.
- 이 플러그인에서 만든 LUT를 같은 플러그인 위에 다시 얹으면 색이 두 번 적용됩니다.

## 17. Source 색공간 목록

Source 메뉴는 "감마 / 색공간" 형식이며 알파벳 순서로 나열됩니다.

| 메뉴 | 주로 쓰는 카메라·환경 |
|---|---|
| ACEScct / ACES AP1 | ACES 작업 공간 |
| Apple Log / Rec.2020 | iPhone 15 Pro 이후 Apple Log |
| ARRI LogC3 EI800 / ARRI Wide Gamut 3 | ALEXA Mini, ALEXA LF 등 |
| ARRI LogC4 / ARRI Wide Gamut 4 | ALEXA 35 |
| BMDFilm Gen 5 / BMD Wide Gamut | Blackmagic 카메라(Gen 5) |
| Canon Log / Cinema Gamut | Canon Log 1세대 |
| Canon Log 2 / Cinema Gamut | Canon Log 2 |
| Canon Log 3 / Cinema Gamut | Canon Log 3 |
| DaVinci Intermediate / DaVinci Wide Gamut | Resolve의 DaVinci Wide Gamut 작업 공간(기본값) |
| DJI D-Log / D-Gamut | DJI D-Log |
| Fujifilm F-Log / Rec.2020 | Fujifilm F-Log |
| Fujifilm F-Log2 / Rec.2020 | Fujifilm F-Log2 |
| Leica L-Log / Rec.2020 | Leica L-Log |
| Linear / ACES AP1 (ACEScg) | 선형 ACEScg |
| Linear / Rec.709 | 선형 Rec.709 |
| Nikon N-Log / Rec.2020 | Nikon N-Log |
| Panasonic V-Log / V-Gamut | Panasonic V-Log |
| Rec.709 Gamma 2.4 / Rec.709 | 일반 Rec.709 영상 |
| RED Log3G10 / REDWideGamut | RED IPP2 |
| Sony S-Log2 / S-Gamut | Sony S-Log2 |
| Sony S-Log3 / S-Gamut3 | Sony S-Log3 + S-Gamut3 |
| Sony S-Log3 / S-Gamut3.Cine | Sony S-Log3 + S-Gamut3.Cine |
| sRGB Gamma / Rec.709 | sRGB 이미지 |

- DJI D-Log M, D-Log2, GoPro Protune, Z CAM Z-Log2는 아직 없습니다. 이런 영상은 Resolve의 Color Space Transform으로 DaVinci Wide Gamut / Intermediate로 바꾼 뒤 `DaVinci Intermediate / DaVinci Wide Gamut`을 고르세요.
- Source는 Print 모드에서는 숨겨지고(Negative 출력을 그대로 받음), Halation & Grain Only 모드에서는 Rec.709로 고정됩니다.

## 18. 키프레임과 저장된 프로젝트

- **키프레임은 슬라이더에만 걸 수 있습니다.** 메뉴, 체크박스, 경로 입력은 키프레임 대상이 아닙니다. 장면마다 스톡이나 룩을 바꾸려면 노드나 클립을 나누세요.
- 룩을 고를 때 키프레임이 걸린 슬라이더는 건드리지 않습니다.
- 그레인, 위브, 브리딩, 먼지는 프레임 번호를 기준으로 만들어져 같은 프레임은 항상 같은 결과가 나옵니다.
- **개발 중에는 저장된 프로젝트의 호환을 보장하지 않습니다.** 파라미터 이름과 메뉴 순서가 버전마다 바뀔 수 있으니, 새 버전을 설치한 뒤에는 노드를 다시 적용하세요.

## 19. 알아 두면 좋은 점과 면책

- Physical density 엔진에서 데이터시트 곡선을 쓰는 스톡도 표준 노광·현상 조건의 대표값을 근사한 것입니다. 실제 필름과 똑같은 결과를 보장하지는 않습니다. 나머지 스톡, 룩, 캠코더 값은 측정값이 아니라 근사값입니다.
- 할레이션은 DaVinci Resolve Film Look Creator의 할레이션 모양을 참고해 맞췄습니다.
- 이 플러그인은 독자 구현이며 Kodak, Fujifilm, Agfa, Ilford, Harman, Foma, Cinestill, Lomography, Rollei, Blackmagic Design, Filmbox, Dehancer와 관련이 없습니다. 필름과 제품 이름은 설명을 위한 참고 이름입니다.
- 3장과 4장의 비교 그림은 플러그인의 엔진(CPU)으로 만들었습니다. 원본 사진은 저작권이 없는 공개 사진입니다(너구리: public-domain-image.com, 발사대: SpaceX).
