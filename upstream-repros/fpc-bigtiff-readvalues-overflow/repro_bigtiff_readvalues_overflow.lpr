program repro_bigtiff_readvalues_overflow;
{$mode objfpc}{$H+}
uses
  SysUtils, Classes, FPImage, FPReadTIFF;

{ 231-byte BigTIFF (II 43) caught by lazcpp-lab fuzz_fcl_image_criot
  (Variant=1 iter=189). Tag 258 (BitsPerSample, SHORT=3) declares
  EntryCount = $8000000000000003. In TFPReaderTiff.ReadValues
  (fpreadtiff.pas:1806), 2 * EntryCount wraps modulo 2^64 to 6 bytes,
  bypassing allocation failure and reaching SetLength(IFD.BitsPerSampleArray, Count)
  at fpreadtiff.pas:897 (ERangeError with -Cr). }
const
  BadBigTiff: array[0..230] of Byte = (
    $49,$49,$2b,$00,$08,$00,$00,$00,$10,$00,$00,$00,$00,$00,$00,$00,
    $08,$00,$00,$00,$00,$00,$00,$00,$00,$01,$04,$00,$01,$00,$00,$00,
    $00,$00,$00,$00,$04,$00,$00,$00,$00,$00,$00,$00,$01,$01,$04,$00,
    $01,$00,$00,$00,$00,$00,$00,$00,$02,$00,$00,$00,$00,$00,$00,$00,
    $02,$01,$03,$00,$03,$00,$00,$00,$00,$00,$00,$80,$c0,$00,$00,$00,
    $00,$00,$00,$00,$03,$01,$03,$00,$01,$00,$00,$00,$00,$00,$00,$00,
    $01,$00,$00,$00,$00,$00,$00,$00,$06,$01,$03,$00,$01,$00,$00,$00,
    $00,$00,$00,$00,$02,$00,$00,$00,$00,$00,$00,$00,$11,$01,$04,$00,
    $02,$00,$00,$00,$00,$00,$00,$00,$c8,$00,$00,$00,$00,$00,$00,$00,
    $15,$01,$03,$00,$01,$00,$00,$ff,$ff,$ff,$ff,$00,$03,$00,$00,$00,
    $00,$00,$00,$00,$16,$01,$04,$00,$01,$00,$00,$00,$00,$00,$00,$00,
    $01,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,
    $08,$00,$08,$00,$08,$00,$00,$00,$d0,$00,$00,$00,$dc,$00,$00,$0e,
    $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,
    $00,$00,$00,$00,$00,$00,$ee
  );

  { Valid 4x2 8-bit RGB baseline TIFF control }
  GoodTiff: array[0..163] of Byte = (
    $49,$49,$2a,$00,$08,$00,$00,$00,$09,$00,
    $00,$01,$04,$00,$01,$00,$00,$00,$04,$00,$00,$00,
    $01,$01,$04,$00,$01,$00,$00,$00,$02,$00,$00,$00,
    $02,$01,$03,$00,$03,$00,$00,$00,$7a,$00,$00,$00,
    $03,$01,$03,$00,$01,$00,$00,$00,$01,$00,$00,$00,
    $06,$01,$03,$00,$01,$00,$00,$00,$02,$00,$00,$00,
    $11,$01,$04,$00,$01,$00,$00,$00,$80,$00,$00,$00,
    $15,$01,$03,$00,$01,$00,$00,$00,$03,$00,$00,$00,
    $16,$01,$04,$00,$01,$00,$00,$00,$02,$00,$00,$00,
    $17,$01,$04,$00,$01,$00,$00,$00,$18,$00,$00,$00,
    $00,$00,$00,$00,
    $08,$00,$08,$00,$08,$00,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0
  );

procedure RunCase(const LabelStr: string; const Data: array of Byte);
var
  MS: TMemoryStream;
  Img: TFPMemoryImage;
  R: TFPReaderTIFF;
begin
  MS := TMemoryStream.Create;
  Img := TFPMemoryImage.Create(0, 0);
  R := TFPReaderTIFF.Create;
  try
    MS.WriteBuffer(Data[0], Length(Data));
    MS.Position := 0;
    try
      Img.LoadFromStream(MS, R);
      WriteLn(LabelStr, ': OK ', Img.Width, 'x', Img.Height);
    except
      on E: Exception do
        WriteLn(LabelStr, ': EXC ', E.ClassName, ': ', E.Message);
    end;
  finally
    R.Free;
    Img.Free;
    MS.Free;
  end;
end;

begin
  RunCase('BAD', BadBigTiff);
  RunCase('GOOD', GoodTiff);
end.
