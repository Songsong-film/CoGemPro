# 테스트 차트

그레인, 할레이션, 농도 곡선을 한 장으로 검수하는 차트입니다(DaVinci Wide Gamut / Intermediate, 16비트 TIFF, 0 = 18 % 회색).

- `make_chart.py OUTDIR [--f32]`: 차트 UHD, HD와 좌표(`layout.json`)를 만듭니다.
- `measure.py reference OUTDIR REFDIR`: CPU 엔진으로 기준 이미지와 `reference.json`을 만듭니다(먼저 `--f32`로 차트를 만들 것). **색, 그레인, 할레이션을 의도적으로 바꾼 뒤에는 다시 만들어야 합니다.**
- `measure.py check curve_print=a.tif halation=b.tif ...`: Resolve에서 내보낸 TIFF를 기준과 비교해 PASS / CHECK / FAIL로 판정합니다. 항목별 플러그인 설정은 `measure.py`의 `TESTS`, 허용 오차는 `TOL`에 있습니다.

필요한 것: numpy, Pillow, tifffile(LZW TIFF를 읽으려면 imagecodecs). 기준은 이 엔진의 CPU 결과라서, 통과는 "설계대로 동작한다"는 뜻이지 "실제 필름과 같다"는 뜻이 아닙니다.
