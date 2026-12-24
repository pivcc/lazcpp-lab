program repro_psd_alloc_preflight;
{$mode objfpc}{$H+}
uses
  SysUtils, Classes, FPImage, FPReadPSD;

{ 81-byte PSD caught by lazcpp-lab fuzz_fcl_image_criot (PSD ORACLE_SLOW):
  Channels = 65535, Height = 2, Width = 11268, Depth = 8, Mode = 3 (RGB).
  TFPReaderPSD.AnalyzeHeader (fpreadpsd.pas:251-254) allocates
  FLineSize = 1,476,899,400 bytes (~1.477 GB) before reading or validating
  the compression type and stream length, stalling ~0.8-1.1 s natively
  (~19.1 s under Valgrind) before raising 'Unknown compression type'. }
const
  BadPsd: array[0..80] of Byte = (
    $38,$42,$50,$53,$00,$01,$00,$00,$00,$00,$ff,$ff,$ff,$ff,$00,$00,
    $00,$02,$00,$00,$2c,$04,$00,$08,$00,$03,$00,$00,$00,$00,$00,$00,
    $00,$20,$38,$42,$49,$4d,$03,$ed,$00,$00,$00,$00,$00,$10,$00,$48,
    $00,$00,$00,$01,$00,$01,$00,$48,$00,$00,$00,$01,$1b,$01,$00,$00,
    $00,$00,$00,$00,$00,$00,$00,$ff,$ff,$ff,$ff,$00,$00,$00,$00,$00,
    $00
  );

  { Valid 4x2 8-bit RGB uncompressed PSD control (96 bytes) }
  GoodPsd: array[0..95] of Byte = (
    $38,$42,$50,$53,$00,$01, 0,0,0,0,0,0,
    $00,$03,                 // channels = 3
    $00,$00,$00,$02,         // height = 2
    $00,$00,$00,$04,         // width = 4
    $00,$08,                 // depth = 8
    $00,$03,                 // mode = RGB
    $00,$00,$00,$00,         // color mode len = 0
    $00,$00,$00,$20,         // image resources len = 32
    $38,$42,$49,$4d,$03,$ed,$00,$00,$00,$00,$00,$10,
    $00,$48,$00,$00,$00,$01,$00,$01,$00,$48,$00,$00,$00,$01,
    $00,$00,$00,$00,         // layer & mask len = 0
    $00,$00,                 // compression = 0 (raw)
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0
  );

procedure RunCase(const LabelStr: string; const Data: array of Byte);
var
  MS: TMemoryStream;
  Img: TFPMemoryImage;
  R: TFPReaderPSD;
  T0, Dt: QWord;
  HS: THeapStatus;
begin
  MS := TMemoryStream.Create;
  Img := TFPMemoryImage.Create(0, 0);
  R := TFPReaderPSD.Create;
  try
    MS.WriteBuffer(Data[0], Length(Data));
    MS.Position := 0;
    T0 := GetTickCount64;
    try
      Img.LoadFromStream(MS, R);
      Dt := GetTickCount64 - T0;
      HS := GetHeapStatus;
      WriteLn(LabelStr, ': OK ', Img.Width, 'x', Img.Height, ' ms=', Dt, ' heap_used=', HS.TotalAllocated);
    except
      on E: Exception do
      begin
        Dt := GetTickCount64 - T0;
        WriteLn(LabelStr, ': EXC ', E.ClassName, ': ', E.Message, ' ms=', Dt);
      end;
    end;
  finally
    R.Free;
    Img.Free;
    MS.Free;
  end;
end;

begin
  RunCase('BAD', BadPsd);
  RunCase('GOOD', GoodPsd);
end.
