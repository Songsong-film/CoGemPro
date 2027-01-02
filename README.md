# CoGem Pro 1.5.0.1 README (개발 문서)

> 이 플러그인은 Anthropic의 Claude를 이용해 제작했습니다.

DaVinci Resolve용 OpenFX 필름 에뮬레이션 플러그인입니다. 카메라 영상(로그나 Rec.709)에 필름의 색, 프린트, 할레이션, 그레인, 블룸, 먼지, 위브를 입히고, 23개의 룩 프리셋(필름 룩 15개, 오리지널 룩 8개), 별도의 농도 기반 Physical Film Engine, LUT 생성 기능을 제공합니다. 1.1부터는 일반 카메라 영상을 가정용 캠코더(Hi8, MiniDV, VHS-C, HDV) 느낌으로 바꾸는 **Camcorder 모드**도 있습니다.

## 목차
1. [소개와 상태](#1-소개와-상태)
2. [설치와 제거](#2-설치와-제거)
3~12. [사용법과 컨트롤](docs/USER_GUIDE.md)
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
| Windows | `CoGemPro-Setup-1.5.0.1.exe` 실행 | `C:\Program Files\Common Files\OFX\Plugins\CoGemPro.ofx.bundle` |
| macOS | `CoGemPro-1.5.0.1.pkg` 실행(또는 `sudo ./installer/install.sh`) | `/Library/OFX/Plugins/CoGemPro.ofx.bundle` |
| Linux | `sudo dpkg -i cogem-pro_1.5.0.1_amd64.deb`(또는 `sudo ./installer/install.sh`) | `/usr/OFX/Plugins/CoGemPro.ofx.bundle` |

- **제거**: Windows는 앱 제거(설정 > 앱), macOS와 Linux는 `sudo ./installer/uninstall.sh` 또는 위 번들 폴더를 삭제합니다.
- **OpenFilm Emulator에서 이름이 바뀐 경우**: 번들 이름이 `OpenFilmEmulator.ofx.bundle`에서 `CoGemPro.ofx.bundle`로 바뀌었고 **내부 플러그인 ID도 `com.openfilm.FilmEmulator`에서 `com.cogem.CoGemPro`로 바뀌었습니다.** 그래서 OpenFilm Emulator로 저장한 프로젝트의 노드는 CoGem Pro와 연결되지 않으므로 다시 적용해야 합니다(파라미터 이름은 그대로입니다). 설치 프로그램은 예전 번들을 지우지 않습니다. 예전 `OpenFilmEmulator.ofx.bundle`을 지우지 않으면 두 플러그인이 함께 보이고, 예전 이름은 Resolve가 만든 `OFXPluginCacheV2.xml`에 남아 있을 수 있습니다.
- **개발 중에 설치했던 이전 빌드**(버전 표기가 2.0.0이었던 것)는 **먼저 제거**한 뒤 1.0.0을 설치하세요. 1.0.0은 번호만 낮아졌을 뿐 같은 플러그인이라, 두 개가 남아 있으면 Resolve가 번호가 높은 쪽을 쓸 수 있습니다. Linux에서 `.deb`를 덮어 설치할 때 다운그레이드 경고가 나오면 `sudo dpkg -i --force-downgrade ...`를 사용합니다.
- 서명하지 않은 설치 파일은 Windows SmartScreen이나 macOS Gatekeeper 경고가 뜹니다. 서명 방법은 `docs/SIGNING.md`에 있습니다.
- 설치 후 **Resolve를 다시 시작**하세요.

## 3~12. 사용법, 컨트롤, 룩, 스톡, Source, 문제 해결

사용자용 내용(빠른 시작, 모든 컨트롤의 범위와 기본값, Look 프리셋, 필름 스톡, Source 색공간, GPU 문제 해결, 키프레임)은 **[docs/USER_GUIDE.md](docs/USER_GUIDE.md)** 한 곳에만 둡니다. README에 같은 내용을 한 번 더 쓰면 두 파일이 서로 달라지므로, 이 README는 상태, 빌드와 테스트, 변경 내역, 엔진 설명만 다룹니다. (아래 장 번호는 예전 번호를 그대로 둡니다.)

## 13. 개발자용: 빌드, 테스트, 서명
**빌드**
1. OpenFX SDK: `git clone https://github.com/AcademySoftwareFoundation/openfx`(GitHub Actions는 `.github/workflows/build.yml`의 `OPENFX_REF`에 적힌 커밋으로 고정해서 받습니다. 이 커밋으로 빌드와 테스트를 확인했습니다. 더 새 SDK는 그 한 줄만 바꿔 시험합니다.)
2. `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DOFX_SDK_DIR=/경로/openfx`
3. `cmake --build build --config Release` → `build/CoGemPro.ofx.bundle`
4. **CUDA 커널 미리 컴파일(Windows/Linux)**: 빌드 PC에 CUDA Toolkit의 NVRTC(`nvrtc64_*.dll` / `libnvrtc.so`)가 있으면 설정 단계에서 `tools/gen_ptx.cpp`가 커널을 CUDA로 변환하고 NVRTC로 PTX를 만들어 플러그인에 넣습니다. nvcc가 아니라 NVRTC를 쓰므로 호스트 컴파일러가 관여하지 않아 Visual Studio 버전(2026 포함)과 무관합니다(nvcc 12.0은 MSVC 14.5x의 STL 헤더에서 `STL1002`로 실패했음). 아키텍처는 그 NVRTC가 지원하는 가장 낮은 것(CUDA 12.x는 compute_52, 13.x는 compute_75)이며 `-DOPENFILM_PTX_ARCH=`로 바꿀 수 있습니다. NVRTC를 못 찾거나 실패하면 경고만 내고 PTX 없이 빌드합니다(이때 CUDA는 실행 PC에 NVRTC가 있어야 함). 배포용 빌드는 `-DOPENFILM_REQUIRE_CUDA_PTX=ON`으로 PTX가 없으면 실패하게 합니다(GitHub Actions는 `pip install nvidia-cuda-nvrtc-cu12==12.0.140`으로 받은 NVRTC를 `CUDA_PATH`로 지정해 이렇게 빌드). CUDA_PATH 환경변수나 `/usr/local/cuda`에서 툴킷을 찾습니다.
5. Resolve의 GPU 프레임 경로는 CMake 옵션 `OPENFILM_HOST_GPU`(기본 켜짐)로 빌드됩니다. 이 부분이 빌드되지 않으면 `-DOPENFILM_HOST_GPU=OFF`로 끄면 자체 장치 경로만 남습니다.

**설치 프로그램**: Windows는 Inno Setup 설치 후 `iscc installer\windows\CoGemPro.iss`, macOS는 `./installer/macos/build_pkg.sh`(배포용은 Developer ID 서명과 공증 필요), Linux는 `./installer/linux/build_deb.sh`. 세 OS를 한 번에: 이 폴더를 GitHub에 올리면 `.github/workflows/build.yml`이 각 OS에서 빌드와 테스트를 하고 설치 프로그램을 Artifacts로 올립니다. 코드 서명은 `docs/SIGNING.md`를 보세요. `v1.5.0`처럼 `src/Version.h`와 같은 번호의 태그를 올리면 같은 워크플로가 세 설치 파일을 GitHub Release로 올립니다(`git tag v1.5.0 && git push origin v1.5.0`, 아직 실제 태그로 시험하지 않음).

**테스트**(저장소 폴더에서 실행, 마지막 플러그인 테스트만 OpenFX SDK와 빌드 결과가 필요)
```
g++ -std=c++14 -O2 -Wall -Wextra -pthread tests/test_engine.cpp -o t && ./t
g++ -std=c++14 -O2 -Wall -Wextra -pthread tests/test_gpu.cpp -o tg -ldl && ./tg
g++ -std=c++14 -O2 -pthread -Itests tests/test_fuzz.cpp -o tf -ldl && ./tf 150 1   # 무작위 파라미터 검사
bash tests/run_dialect_tests.sh
bash tests/run_cuda_mock_tests.sh     # Linux: CUDA 대체 경로(가짜 드라이버)
bash tests/run_plugin_tests.sh /경로/openfx build/CoGemPro.ofx.bundle/Contents/*/CoGemPro.ofx   # Linux / macOS: 빌드한 플러그인(OpenFX SDK 필요)
```
엔진 테스트는 색 처리 항등성, 스레드 간 결과 일치, 로그 커브, 그레인(크기, 부드러움, 프레임 간 상관), 할레이션 모양, 메뉴 구성, 룩, LUT, Physical Film Engine의 농도 단조성과 전체 렌더 경로, 버전 일치 등을 확인합니다. GPU 테스트는 GPU 없이 커널을 CPU에서 실행해 엔진 결과와 비교하고, 변환 테스트는 CUDA와 Metal 변환본으로 같은 일을 합니다(Windows CI에서는 둘 다 건너뜁니다). 무작위 검사(`tests/test_fuzz.cpp`)는 무작위 파라미터 조합으로 CPU와 에뮬레이션한 GPU 결과, LUT와 한 픽셀 렌더, 회색 램프의 단조성을 확인합니다(2026-12 코드 리뷰에서 오류 3건을 찾은 방법이며 Linux CI에서 실행). 모든 슬라이더를 끝값에 놓은 조합은 부동소수 오차만으로 CPU와 GPU가 달라져 `FUZZ_EXTREME=1`일 때만 만듭니다. CUDA 대체 경로 테스트는 가짜 드라이버와 NVRTC로 아키텍처 폴백, NVRTC가 없을 때의 CPU 처리, 리소스 해제를 확인합니다. 플러그인 테스트(`tests/ofx_mock/`)는 빌드한 `CoGemPro.ofx`를 가짜 OpenFX 호스트에 올려 새 인스턴스와 저장된 프로젝트의 시작 상태, 모든 Look의 적용, Stock 변경 시 Custom 전환, 이전 / 다음 Look, 비활성·숨김 컨트롤, CPU 렌더 결과(줄 여백이 있는 버퍼 포함), LUT Generator를 확인합니다. 가짜 호스트이므로 Resolve 고유의 동작은 따로 확인해야 합니다.

**속도 측정**: `g++ -std=c++14 -O2 -pthread tests/bench_engine.cpp -o bench && ./bench 3840 2160` 은 대표 설정 9가지(두 엔진, 데이터시트 스톡, 흑백, 그레인 모델, 프린트 출력)의 CPU 프레임 시간과 출력 해시를 보여 줍니다. 최적화 전후로 해시가 같으면 결과가 비트 단위로 같습니다(`OPENFILM_THREADS=1`이면 시간이 더 안정적입니다).

**작업 규칙**: CPU 엔진과 GPU 커널은 항상 같은 수식으로 유지하고, 바꾼 뒤에는 위 세 테스트를 모두 실행합니다. 버전은 `src/Version.h`가 기준이고 `CMakeLists.txt`, `resources/Info.plist`, 설치 프로그램 스크립트와 일치해야 합니다(테스트가 확인).

**필름 데이터 다시 만들기(1.4.0)**: `src/FilmProfiles.h`는 손으로 고치지 않고 `tools/filmdata/`에서 만듭니다. 데이터시트 PDF(주소는 `tools/filmdata/sources.py`)를 한 폴더에 받은 뒤 `pip install pymupdf colour-science scipy pillow` → `python3 -I tools/filmdata/extract.py <PDF 폴더>`(곡선 추출, `tools/filmdata/data/*.json`) → `python3 -I tools/filmdata/gen.py`(행렬 계산과 헤더 생성). 새 스톡은 `sources.py`에 차트 위치를, `stocks.py`에 스톡 이름과 광원을 넣습니다.

**사용자 설명서 PDF 다시 만들기**: `docs/USER_GUIDE.md`를 고친 뒤 `python3 tools/docs/build_guide.py`(`pip install markdown`과 Chromium 필요). 엔진이나 룩이 바뀌어 그림이 달라지면 먼저 `python3 tools/docs/figures.py`를 실행합니다.

**주요 폴더**: `src/FilmEngine.h`(필름 엔진), `src/PhysicalFilm.h`와 `src/FilmProfiles.h`(물리 엔진과 데이터시트 테이블), `src/ParamTable.h`(파라미터, 그룹, 룩), `src/ParamRead.h`(값 읽기, Source / Stock 메뉴 번호 변환), `src/UiState.h`(메뉴에 따른 컨트롤 활성·숨김 규칙), `src/CoGemPro.cpp`(OpenFX 연결), `src/LutExport.h`(LUT), `src/GpuEngine.h`와 `src/gpu/`(GPU), `tools/filmdata/`(데이터시트 디지털화), `tools/docs/`(설명서 그림과 PDF), `tests/`, `installer/`, `docs/`.

## 14. 변경 내역
### 다음 버전
- **Vision3 그레인을 데이터시트에 맞춤(Physical density 엔진, Grain Model Density)**: Kodak Vision3 50D / 250D / 200T / 500T와 이 필름으로 만든 Cinestill 50D / 400D / 800T는 이제 Kodak 시트의 rms Granularity 차트(48µm 구멍으로 잰 층별 농도의 표준편차)를 그대로 따릅니다. 전에는 세 층에 거의 같은 그레인을 넣어 500T의 파랑이 실제의 20~50%였습니다.
  - 기본 설정(Style 250D, Gauge 35mm, Strength 1, 3840 폭)에서 잰 500T 회색의 rms x 1000: 빨강 / 초록 / 파랑 8.3 / 9.7 / 9.3 → 6.3 / 7.7 / 19.4(Kodak 6.3 / 7.6 / 19.4). 네 필름의 세 층 모두 -4, 0, +4스톱에서 시트와 4% 안에서 같습니다(`tests/test_engine.cpp`). 1920 폭에서는 픽셀이 커서 약 8~10% 작게 나옵니다.
  - 화면에서는 파랑과 노랑의 색 알갱이가 더 보입니다. 밝기의 그레인은 비슷합니다. 줄이려면 Grain > Channel Mix > Blue나 Saturation을 내리면 됩니다.
  - 50D, 250D, 200T도 회색에서 파랑이 전의 약 2~2.4배가 됩니다. 빨강과 초록은 50D가 10~30% 늘고, 250D는 10% 안에서 같고, 200T는 15% 안팎 줄어듭니다. 시트에 이 차트가 없는 나머지 스톡, Exposure 모델, Look-based 엔진의 그레인은 그대로입니다.
  - 추정이 들어간 부분: 차트는 그레인의 양만 알려 주므로 알갱이의 크기는 전과 같습니다. 35mm가 아닌 Gauge와 Style의 배율도 전과 같습니다.
  - 차트는 `tools/filmdata/gran.py`로 읽습니다(200T는 벡터, 나머지는 그림이라 몇 % 오차).

### 1.5.0.1
- **캠코더 모드를 실제 캠코더에 가깝게 다시 만듦**: 이전에는 원본 해상도 위에 흐림, 노이즈, 어두운 가로줄을 얹어서 선명한 영상에 필터를 씌운 듯 보였습니다. 이제 화면을 기기의 해상도(720 x 480, HDV 1440 x 1080)로 만들고 실제 신호 순서대로 처리한 뒤 확대합니다(`renderCamcorder`, 표는 `kCamc`).
  - 센서와 카메라: 픽셀 면적 평균, CCD 스미어(새 슬라이더 CCD Smear), 채널별로 딱 잘리는 하이라이트와 직선 니, 어두운 곳과 흰색 근처의 색 억제, 한계와 코어링이 있는 윤곽 강조.
  - 테이프: 휘도와 색의 해상도를 규격별 수치(VHS 240줄 / 색 40줄, Hi8 400 / 40, DV 500 / 색 4:1:1, HDV 4:2:0)에 맞춤. Tape Wear(새 슬라이더)는 줄 흔들림, 헤드 스위칭, 드롭아웃, 디지털 테이프의 어긋난 블록.
  - Interlace: 어두운 줄을 그리던 것을 필드 하나를 두 번 보여 주는 방식으로 바꿈. 기본값 0.25 → 0.5. 움직임의 빗살 무늬는 앞뒤 프레임이 필요해 넣지 않았습니다.
  - 톤, 색, 노이즈, 테이프 손상의 양은 추정이며 실제 기기를 측정한 값이 아닙니다.
- **JPEG Damage 그룹 추가(Camcorder 안)**: Compression(기기 자체의 DV / MPEG-2 압축), JPEG Damage(8 x 8 DCT와 JPEG 표준 T.81 부록 K의 양자화 표), Broken Blocks(손상된 블록). 양자화 반올림을 짧은 경사로 바꿔 CPU와 GPU의 마지막 자리 차이로 블록이 달라지지 않습니다.
- **속도(Camcorder)**: 처리 해상도가 줄어 4K CPU 렌더링이 MiniDV 177 → 86 ms, VHS-C 247 → 84 ms, HDV 175 → 134 ms(4스레드). 실제 그래픽카드에서는 재지 못했습니다.
- **버전 표기**: 네 자리(1.5.0.1)를 씁니다. OpenFX의 플러그인 버전은 두 자리뿐이라 1.5로 남고, 전체 버전은 설명 문구와 설치 파일에 들어갑니다.
- **물리 엔진 색 정확도**: Physical density 엔진의 색 편향을 원본 데이터시트와 대조해, 계산 오류는 고치고 필름의 성질은 남겼습니다. Kodak 2383과 Endura 출력은 바뀌지 않습니다(아래의 Neopan 400과 슬라이드 제외).
  - 슬라이드 5종(Velvia 50 / 100, Provia 100F, Astia 100F, Ektachrome E100): 회색을 맞추려고 화면 전체에 색 필터를 씌우듯 보정해서, 투명해야 할 흰색에 색이 묻었습니다(Velvia 50은 빨강이 초록보다 27 % 강했고, E100은 파랑이 16 % 약했음). 차트의 Status A 농도를 염료 양으로 바꾼 뒤 염료 양을 맞추는 방식으로 고쳐 흰색과 회색이 모두 무채색입니다. 회색 단계의 평균 색 편차(CIELAB 채도)가 3.5에서 0.8로 줄었습니다.
  - Fujifilm 3513DI: Status A 농도를 염료 양으로 그대로 쓰던 것과 세 층의 위치를 짐작으로 맞추던 것을 고쳤습니다(Fujifilm 매뉴얼의 중성 목표 농도 R 1.10, G 1.05, B 1.05 사용). 회색 단계에서 세 채널의 최대 차이가 화면값 0.064에서 0.039로 줄었습니다. 남은 편차는 차트의 세 곡선 모양이 서로 달라 생기는 것입니다. 회색보다 2~3스톱 어두운 곳은 전에는 푸른빛, 이제는 약한 황록빛입니다. 분광 감도와 염료는 여전히 2383에서 빌린 추정입니다.
  - Neopan 400: 기준 곡선으로 시트의 EI 800 현상 시간(8¾분)을 쓰고 있었습니다. EI 400의 7½분으로 바로잡아 기본 대비가 낮아집니다.
- **실측 Push/Pull 7종**: Tri-X 400, T-Max 100, T-Max 400, T-Max P3200, Neopan 400, Fomapan 400, Portra 800은 Physical density 엔진의 Push/Pull이 모든 스톡에 같은 공식 대신 데이터시트의 현상 시간별 곡선을 따릅니다. 예를 들어 Portra 800의 +1은 회색을 0.46에서 0.68로 올립니다(공통 공식은 0.59). 나머지 스톡은 시트에 시간별 곡선이 없어 공통 공식을 그대로 씁니다.
  - 추정이 들어간 부분: T-Max 100의 현상 시간(PDF에서 숫자를 읽을 수 없어 곡선의 대비로 계산), Fomapan 400의 증감 시간(시트에 없어 Kodak 흑백의 중간값), P3200의 +2(차트 범위 밖), Neopan 400과 Portra 800의 Pull(Push 쪽 변화를 반대로 적용, Portra 800은 색이 생기지 않게 세 층의 평균 변화를 씀).
  - Portra 800을 Push하면 회색 근처의 어두운 톤에 약한 자주빛이 돕니다. Kodak의 Push 1과 Push 2 차트에서 초록 층의 농도가 빨강과 파랑 층보다 덜 늘기 때문이며, 필름의 특성으로 보고 남겼습니다.
- **렌더링 속도 개선**: CPU 엔진이 약 2.8배 빨라졌습니다(`tests/bench_engine.cpp` 9가지 설정 합계, 4K 4스레드 16.8초 → 5.9초, 기본 설정 한 프레임 1.96초 → 0.67초). GPU는 4K 기본 설정에서 한 프레임의 커널 실행이 141회에서 62회로, 쓰는 화면 버퍼가 122장에서 54장으로 줄었습니다. 실제 그래픽카드에서의 속도는 아직 재지 못했습니다.
  - 결과 차이: 이전 버전과 비트 단위로 같지는 않습니다. 9가지 설정(1080p)과 다른 출력·모드·스톡·Push/Pull 40가지(960x540)에서 화면 출력의 최대 차이는 0.00080(10비트 한 단계는 0.00098)이고 평균은 0.000001 이하입니다. 큰 차이는 거의 검은 픽셀 몇 개에서만 납니다. Look-based 엔진의 Linear 출력은 값이 130 안팎까지 커지므로 비율로 보면 최대 0.0007%입니다.
  - 블러: 박스 블러 세 번을 축마다 한 번의 가중합(`makeBoxFir`, GPU는 `k_firH` / `k_firV`)으로 합쳤습니다. 수식으로는 같은 블러입니다. 반경이 큰 블러는 이동합 세 개를 이어 한 번에 지나갑니다. 헐레이션 네 층은 축소된 해상도에서 바로 읽어 한 번에 더합니다.
  - 픽셀 계산: 두 엔진의 CPU 픽셀 단계를 네 픽셀씩 계산합니다(`src/Simd.h`, SSE2 / NEON, 없으면 일반 코드). log2와 exp2는 다항식으로 바꿨습니다(log2 오차 0.000005스톱). 데이터시트 곡선은 구간마다 3차식 계수를 미리 구해 두고 CPU와 GPU가 같은 식으로 읽습니다.
- **Fine Detail이 HD에서 작동하지 않던 오류 수정(CPU, GPU)**: Fine Detail의 블러(1920 폭, Fine Size 1에서 0.8픽셀)를 정수 반지름으로 반올림하면서 0이 되어 슬라이더를 움직여도 그림이 그대로였습니다. 이제 소수 반지름으로 계산해 모든 해상도에서 작동합니다(`fineDetailRadius`). Fine Detail을 쓰는 설정의 결과가 바뀌며, 이 값을 쓰는 오리지널 룩 8개도 HD에서 조금 달라집니다.
- **룩을 바꿀 때 이전 룩의 값이 남던 문제 수정**: 오리지널 룩에서 필름 룩으로 바꾸면 노출, 색온도, 블룸, Physical Film Engine 값이 남았습니다. 이제 이전 룩이 정했고 새 룩은 정하지 않는 항목을 기본값으로 되돌립니다. 사용자가 직접 바꾼 값과 키프레임이 있는 항목은 그대로 둡니다(`forLookLeftovers`).
- **사용자 설명서 새로 정리**: `docs/USER_GUIDE.md`를 1부(처음 시작하기: 설치, Source / Output 고르기, 룩 비교 그림, 자주 쓰는 조절, 문제 해결)와 2부(모든 기능)로 나누고, PDF를 1.5.0 기준으로 다시 만들었습니다(1.4.1 PDF는 삭제). 메뉴와 맞지 않던 내용(룩 표의 위브와 먼지, Print Contrast가 켜지는 조건, 빠진 범위)을 `src/ParamTable.h`와 대조해 고쳤습니다. 그림과 PDF는 `tools/docs/`의 스크립트로 다시 만듭니다.
- **데이터시트 스톡 7종 추가(35 → 42종)**: Fuji Astia 100F, Pro 160NS, C200, Reala 100, Neopan 400, Kodak T-Max P3200, Fomapan 400이 Physical density 엔진에서 프리셋 대신 제조사 시트의 감광곡선과 분광 감도를 씁니다. Velvia 100과 Superia 400의 MTF도 빌린 값 대신 자기 차트(Fujifilm Professional Data Guide AF3-207U)를 씁니다.
  - 추정이 들어간 부분: Fomapan 400의 분광 감도(시트의 축에 눈금이 없어 텅스텐 웨지 스펙트로그램으로 읽음), Neopan 400과 Fomapan 400의 MTF(차트가 없어 Tri-X에서 빌림), 컬러 네거티브 3종의 단일 염료 모양(다른 스톡처럼 5219에서 빌림).
- **데이터시트 곡선 전수 점검과 수정**: 기존 35종과 프린트 3종의 저장된 곡선을 원본 차트 위에 겹쳐 확인하고(`tools/filmdata/overlay.py`), 회색 위치를 ISO 감도 정의와 비교했습니다. 잘못 읽은 곳을 고쳤습니다.
  - Kodak 2383 염료: 시안과 마젠타 곡선의 일부가 선에서 벗어나 있었고(최대 약 0.2), 세로축이 약 0.02 어긋나 있었습니다. 수정 후 노랑·마젠타·시안의 합과 시트의 무채색 곡선의 차이가 400~700nm에서 0.05~0.11로 거의 일정합니다(베이스 농도, 전에는 0.05~0.18로 들쭉날쭉). 2383과 이 염료를 빌리는 3513DI를 쓰는 모든 결과의 색이 조금 바뀝니다(500T → 2383, 8비트 기준 평균 1.5).
  - Ilford Delta 3200: 토가 옆 현상 시간의 곡선에 붙어 최소 농도가 높게 읽혔고, 그래서 회색이 0.66스톱 진한 곳에 있었습니다.
  - Fuji Provia 100F: 하이라이트에서 하나로 합쳐지는 세 곡선이 0.04씩 벌어져 있어 흰색에 색이 조금 돌았습니다.
  - 그 밖에 2383 분광 감도의 교차 구간, Ortho Plus 토의 작은 턱, 긴 베지어 구간을 성기게 뽑아 생긴 오차(최대 0.016)를 고쳤습니다. 나머지 스톡은 차트와 맞았습니다.
  - 데이터시트가 없는 컬러 스톡의 층간 효과 세기(데이터시트 스톡의 중앙값)도 2.37에서 2.32로 아주 조금 바뀝니다.
- **플러그인 연결부 정리(CoGemPro.cpp)**: 렌더 결과는 바뀌지 않습니다.
  - 파라미터를 인스턴스를 만들 때 한 번만 찾아 두고 씁니다. 컨트롤 활성·숨김 규칙은 호스트 없이 시험할 수 있게 `src/UiState.h`로 옮겼고, 메뉴를 바꾸면 달라진 컨트롤만 호스트에 알립니다. Look을 고르면 값을 다 쓴 뒤 한 번만 갱신합니다(전에는 바뀐 값마다 갱신).
  - 오류 수정: Grain Model은 Physical density의 네거티브 단계가 있을 때만 쓰이는데, 쓰이지 않는 Look-based 엔진과 Print, Halation & Grain Only 모드에서도 활성으로 보였습니다. 이제 비활성으로 표시됩니다.
  - 빌드한 플러그인을 가짜 OpenFX 호스트에서 시험하는 테스트를 추가했습니다(`tests/run_plugin_tests.sh`, Linux와 macOS CI에서 실행).
- **메뉴 정리(이중 파라미터 제거)**: Source, Stock, Grain Style / Gauge, Dust가 "보이는 메뉴 + 숨겨진 이전 파라미터" 두 개씩으로 되어 있던 것을 파라미터 하나로 줄였습니다. 저장된 프로젝트 호환이 필요 없어서, 숨겨진 파라미터 12개(Source / Stock / Grain Gauge / ISO / Style / Dust의 (old)와 예전 슬라이더 범위)와 이를 맞추던 코드(CoGemPro.cpp의 동기화 약 100줄)를 없앴습니다.
  - Source와 Stock 메뉴는 정렬된 순서가 그대로 파라미터 값이고, 엔진의 번호는 `ParamRead.h`에서 한 번 바꿔 읽습니다. Look 프리셋은 엔진 번호 그대로 두고 적용할 때만 메뉴 위치로 바꿉니다(`lookParamName` / `lookParamValue`).
  - Grain Style / Gauge는 `grainIso` / `grainGauge` 하나씩, Dust는 `dustEnable` + `dustLevel`(엔진이 쓰는 dust 값은 읽을 때 계산)입니다. Halation & Grain Only의 Style 메뉴는 이제 일반 Style 메뉴와 값을 따로 가집니다(전에는 서로 따라갔습니다).
  - 렌더 결과는 같습니다(기본값과 대표 설정 9가지의 엔진 출력 해시가 이전과 같음). 이 버전으로 저장한 프로젝트는 이전 버전에서 열 수 없고, 이전 프로젝트의 Source / Stock / Grain / Dust 설정도 이어지지 않습니다.
- **문서와 CI 정리**: 사용자용 내용은 `docs/USER_GUIDE.md` 한 곳으로 모으고 README에서 같은 내용(3~12장)을 뺐습니다. USER_GUIDE에 Film Sharpness (MTF), Grain Size 위치, Grain Model 설명을 반영했습니다. CI는 OpenFX SDK를 커밋으로 고정하고, 무작위 검사(`tests/test_fuzz.cpp`)를 Linux에서 실행하며, `v` 태그를 올리면 설치 파일을 GitHub Release로 올립니다.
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
  - **그레인 크기의 해상도 의존**: 16장 "그레인 모델과 그레인의 동작" 참고.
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
- **Lab > Push/Pull (1.4.0):** 물리 모드에서는 현상으로 동작합니다. 같은 노출에서 농도가 늘고(+1에서 회색 0.46 → 0.61) 곡선이 가팔라지며 포그가 조금 늘어납니다. Pull은 반대입니다. 다음 버전부터 데이터시트에 현상 시간별 곡선이 있는 7종(Tri-X 400, T-Max 100 / 400 / P3200, Neopan 400, Fomapan 400, Portra 800)은 그 곡선을 따릅니다. 노출 부족을 푸시로 보정하는 실제 사용법과 같습니다.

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

### 필름 선예도 Film Sharpness (MTF) (1.5.0)

**Film Sharpness (MTF)**: Off / Datasheet, 기본 Datasheet. 각 스톡 데이터시트의 MTF 차트를 층(R/G/B)별로 재현합니다. 두 가지가 합쳐진 결과입니다.

- **광산란**: 빛이 유제 안에서 퍼져 층의 노광이 흐려집니다(현상 전, 노광에 적용). 아래층(빨강 감광층)일수록 보통 더 흐립니다.
- **인접 효과**: 현상 중 진한 부분 옆은 현상액이 지치고 옅은 부분 옆은 새 현상액이 들어와, 경계의 진한 쪽은 더 진해지고 옅은 쪽은 더 옅어집니다(현상 후, 농도에 적용). 데이터시트 MTF가 낮은 주파수에서 100%를 넘는 부분이 이것입니다.

필름 위 크기(µm)로 정해지므로 화면에서의 크기는 **Grain > Gauge**를 따릅니다(8mm 5.79mm, 16mm 12.52mm, 35mm 24.89mm, ff35mm 36mm, 65mm 52.48mm 폭을 영상 폭으로 봄). 같은 해상도라도 8mm는 많이 부드러워지고 65mm는 거의 그대로입니다. 1920 폭 Super 35에서는 산란이 1픽셀보다 작아 차이가 작고, 인접 효과(경계에서 몇 픽셀)가 주로 보입니다. DIR Diffusion은 층 사이 억제(색)가 퍼지는 거리로 별개입니다.

- 데이터: 23장의 차트를 읽었습니다(Vision3 50D / 250D / 200T / 500T, Portra 160 / 400 / 800, Ektar 100, Ektachrome E100, T-Max 100 / 400, Tri-X, Double-X, Velvia 50, Provia 100F, Pro 400H와 다음 버전에서 추가한 Velvia 100, Astia 100F, Superia 400, Pro 160NS, Reala 100, C200, T-Max P3200). 층별 차트는 Kodak 컬러 필름뿐이고, 흑백과 Fujifilm 시트는 한 곡선이라 세 층에 같게 씁니다. 모델은 차트에 맞춘 근사이며 대부분 로그 응답 기준 오차 2~5% 이내입니다(`tools/filmdata/gen.py` 보고).
- 차트가 없는 스톡은 같은 계열에서 빌려 씁니다(추정): Gold 200 / Ultramax 400 → Portra 400, HP5 Plus / Neopan 400 / Fomapan 400 → Tri-X, FP4 Plus / Pan F Plus / Delta 100 / Ortho Plus / Acros → T-Max 100, Delta 400 / 3200 → T-Max 400, XP2 Super → Portra 400 녹색층, Eterna 500T / Vivid / 250D → Vision3 500T / 200T / 250D. 데이터시트가 없는 프리셋 스톡은 컬러는 Vision3 500T, 흑백은 Tri-X 값을 씁니다.
- Physical density 엔진의 Full·Negative 모드에서만 작동합니다. 장면의 아주 밝은 점은 산란으로 주변에 조금 번집니다(할레이션과는 별개, 훨씬 좁음).

### 그레인 모델과 그레인의 동작

**Grain Model: Density (Physical density 엔진, 1.5.0)**: 실제 그레인은 현상된 은 입자와 염료 구름이라, 같은 장면이라도 네거티브의 농도에 따라 그레인이 달라집니다. Exposure 모델은 노출에 잡음을 넣으므로 어느 노출에서나 같은 그레인이 나옵니다. Density 모델은 현상된 네거티브의 농도에 그레인을 넣고, 그 그레인이 실제처럼 프린트나 스캔을 거쳐 보입니다.

- **Vision3 50D / 250D / 200T / 500T, Cinestill 50D / 400D / 800T**: 아래의 모델 대신 Kodak 시트의 rms Granularity 차트를 씁니다. 층마다, 농도마다 그레인의 양이 따로 정해집니다(파랑이 빨강과 초록의 2~3배). 나머지 스톡은 차트가 없어 아래 모델을 씁니다.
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

### 데이터시트 프로파일 (1.4.0)

| 스톡 | 데이터시트 | 비고 |
|---|---|---|
| Kodak Vision3 50D / 250D | 5203 / 5207 | 차트가 이미지뿐이라 이미지에서 선을 따라 읽음, 염료는 5219(같은 Vision3 염료) |
| Kodak Vision3 200T / 500T | 5213 / 5219 | PDF 벡터 |
| Cinestill 50D / 400D / 800T | 5203 / 5207 / 5219 | 상자 감도 기준(0 / -0.68 / -0.68스톱), 할레이션 배율은 기존 값 |
| Kodak Portra 160 / 400 / 800, Ektar 100, Gold 200, Ultramax 400 | E-4051 / E-4050 / E-4040, E-4046, E-7022, E-7023 | 중성 염료만 있어 단일 염료 모양은 5219에서 |
| Kodak Tri-X 400, T-Max 100, T-Max 400 | F-4017, F-4016, F-4043 | 권장 현상(D-76) 곡선, 흑백은 중성으로 표시 |
| Ilford HP5 Plus, FP4 Plus, Pan F Plus, Delta 100 / 400 / 3200, XP2 Super, Ortho Plus | ILFORD / HARMAN 기술 자료(1.5.0에서 추가) | 이미지 차트, 상대 노광 축: 회색은 ISO 감도점에서 추정. 현상: HC 1+31 6½ / 8 / 4분, ID-11 8½분(Delta 100), 8분 24°C(Delta 400), 8분 Ḡ0.62(Ortho), DD-X 9분(Delta 3200, EI 3200), C-41(XP2). 분광 감도는 텅스텐 웨지 스펙트로그램에서 광원을 나눔 |
| Fuji Superia 400 | Superia X-TRA 400 | 상대 분광 감도(모양만), 프린트 보정은 Kodak 염료 모양 |
| Fuji Velvia 100 | Velvia 100 | 리버설: 프린트 대신 자체 염료로 영사 |
| Fuji Velvia 50, Provia 100F, Kodak Ektachrome E100 | AF3-960E, AF3-036E, E-4000(1.5.0에서 추가) | 리버설, 자체 분광 감도·단일 염료. 베이스가 화면 흰색에 닿도록 회색 위치를 조정(+0.41 / +0.28 / +0.66스톱). Provia 100F는 이미지 차트(색별 마스크) |
| Fuji Pro 400H | AF3-176E(1.5.0에서 추가) | 자체 분광 감도, 중성 염료만 있어 단일 염료 모양은 5219에서. 네 번째 층은 모델링하지 않음 |
| Fuji Eterna 500T / Vivid / 250D | FUJIFILM Motion Picture Film Manual 8573 / 8543(Vivid 160) / 8563, 500T 분광 감도는 ETERNA 500 브로슈어 KB-501E(1.5.0에서 추가) | 매뉴얼에는 감광곡선만 있음: Vivid·250D의 분광 감도는 Vision3 5219 / 5207, 염료 모양은 셋 다 5219에서 빌림(추정) |
| Fuji Acros 100, Kodak Double-X 5222 | AF3-0258E(Acros II), H-1-5222(1.5.0에서 추가) | 이미지 차트. D-76 20°C 7분 / D-96 6½분. Acros II 분광 감도는 5400K 스펙트로그램에서 광원을 나눔 |
| Fuji Astia 100F | Astia 100F 일본어 시트(다음 버전에서 추가) | 리버설, 자체 분광 감도·단일 염료·MTF. 회색 위치 +0.24스톱 |
| Fuji Pro 160NS / C200 / Reala 100 | 160NS 일본어 시트, C200 시트, Professional Data Guide AF3-207U의 Superia Reala(다음 버전에서 추가) | 자체 분광 감도와 MTF, 단일 염료 모양은 5219에서. C200은 이미지 차트. C200과 Reala의 차트는 표시 감도보다 1스톱 남짓 빠르게 그려져 있어 회색이 그만큼 진함 |
| Fuji Neopan 400 | Neopan 400 일본어 시트(다음 버전에서 추가) | D-76 20°C 7½분(EI 400), 분광 감도는 5400K 스펙트로그램에서 광원을 나눔 |
| Kodak T-Max P3200 | F-4001(다음 버전에서 추가) | T-MAX 현상액 12분(11분과 13분 곡선의 중간, EI 3200) |
| Fomapan 400 | Fomapan 400 Action 04/23(다음 버전에서 추가) | Microphen 8분(7분과 9분 곡선의 중간), 상대 노광: 회색은 감도점에서, 이 현상의 감도가 약 ISO 308이라 0.38스톱 낮춤. 분광 감도 축에 눈금이 없어 추정 |
| (프린트) Kodak Vision 2383 | H-61B, 2383 데이터시트 | END 곡선, 이미지 차트에서 분광 감도·염료 |
| (프린트) Fujifilm Eterna-CP 3513DI | Fujifilm 영화 필름 매뉴얼(사용자 제공 PDF) | Status A 곡선만 있음: 절대 노광 축이 없어 세 층을 매뉴얼의 중성 목표 농도(R 1.10, G 1.05, B 1.05)에서 맞춤, 분광 감도·염료는 2383에서 빌림(추정) |
| (인화지) Kodak Endura Premier | E-4070(사용자 제공 PDF) | PDF 벡터, Status A 반사 농도, D50 관찰, 확대기 3200K로 인화 농도 계산 |

- **색 섞임**: ColorChecker 24색을 스톡의 기준 광원(T: 3200K, D: D55) 아래에서 데이터시트 분광 감도로 노광한 값에 맞춘 3x3 행렬(행 합 1, 무채색 유지). 평균 오차 0.03~0.09스톱.
- **층간 효과**: 데이터시트는 무채색 노광만 차트로 내므로, 분광 겹침으로 빠지는 채도(약 30%)를 되찾는 세기를 스톡마다 추정해 넣었습니다(무채색은 그대로). 1.5.0부터는 각 층의 현상 농도를 따르는 억제(DIR)로 계산해 중간톤에서 강하고 토와 숄더에서 약하며, 억제제가 퍼지는 거리(DIR Diffusion)가 있습니다. 층 사이 억제 비율은 공개된 값이 없어 같게 두었습니다. DIR Couplers는 여기에 더해집니다.
- **프린트 보정**: 마스크가 상쇄하지 못하는 네거티브 염료의 불필요 흡수(노랑 염료 → 초록·빨강 인화 대역, 마젠타 → 빨강)를 3x3 행렬로 넣었습니다.
- **2383 → 화면**: 염료 분광 농도를 D65·CIE 1931로 정확히 계산한 결과에 맞춘 두 3x3 행렬(평균 CIEDE2000 0.67).
- 데이터시트를 받지 못했거나 읽을 수 없는 스톡: Harman Phoenix 200(시트 없음), Kentmere 400(시트에 곡선 없음), Fuji Reala Ace·Classic Neg, Kodak ColorPlus·Pro Image·Gold 100·Plus-X·Kodachrome, Agfa, Rollei, Lomography. 이 스톡들은 프리셋 값을 씁니다. PDF를 `tools/filmdata/sources.py`에 추가하면 같은 방법으로 넣을 수 있습니다.

### 정확도 한계

데이터시트 곡선은 표준 노광·현상 조건의 대표값이고, 벡터 차트는 차트 범위의 약 1%, 이미지 차트는 약 1픽셀 정밀도로 읽었습니다. 색 섞임·프린트 보정·화면 변환은 행렬 근사이고 층간 효과 강도는 추정값입니다. 할레이션과 그레인은 여전히 프리셋 값입니다. 데이터시트가 없는 스톡은 기존 룩 기반 근사 프로파일이며, 실제 필름과 같은 재현을 보장하려면 실제 네거티브·프린트의 측정 스캔이 필요합니다.

### GPU 구현

CPU와 GPU는 동일한 농도 수식과 프로파일 변환식을 사용합니다. GPU 커널은 공통 OpenCL C 소스에서 CUDA 및 Metal 코드로 변환되며 OpenCL 경로도 같은 소스를 실행합니다. 테스트의 CPU/GPU 비교는 에뮬레이션 장치 기반이므로 실제 RTX GPU, OpenCL 장치, Apple Silicon Metal 장치와 Resolve 호스트 버퍼에서의 최종 검증은 각 플랫폼 빌드에서 수행해야 합니다.
