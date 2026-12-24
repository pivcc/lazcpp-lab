program repro_tiff_float_palette;
{$mode objfpc}{$H+}
uses
  SysUtils, Classes, FPImage, FPReadTIFF;

{ Minimal 162-byte TIFF caught by lazcpp-lab fuzz_fcl_image_criot (Variant=3 iter=32):
  SampleFormat=3 (IEEEFloat) + Photometric=3 (Palette) + BitsPerSample=32.
  fpreadtiff.pas:282-284 allows 32-bit float samples, then line 338 evaluates
  (1 shl 32) * 3 which wraps to 3 on x86_64, bypassing the palette check.
  Decoding pixel $FFFFFFFF (NaN) raises EInvalidOp at fpreadtiff.pas:552. }
const
  BadTiff: array[0..161] of Byte = (
    $49,$49,$2a,$00,$08,$00,$00,$00,$0b,$00,
    $00,$01,$04,$00,$01,$00,$00,$00,$01,$00,$00,$00, // 256 Width = 1
    $01,$01,$04,$00,$01,$00,$00,$00,$01,$00,$00,$00, // 257 Height = 1
    $02,$01,$03,$00,$01,$00,$00,$00,$20,$00,$00,$00, // 258 BitsPerSample = 32
    $03,$01,$03,$00,$01,$00,$00,$00,$01,$00,$00,$00, // 259 Compression = none
    $06,$01,$03,$00,$01,$00,$00,$00,$03,$00,$00,$00, // 262 Photometric = Palette
    $11,$01,$04,$00,$01,$00,$00,$00,$9e,$00,$00,$00, // 273 StripOffsets = 158
    $15,$01,$03,$00,$01,$00,$00,$00,$01,$00,$00,$00, // 277 SamplesPerPixel = 1
    $16,$01,$04,$00,$01,$00,$00,$00,$01,$00,$00,$00, // 278 RowsPerStrip = 1
    $17,$01,$04,$00,$01,$00,$00,$00,$04,$00,$00,$00, // 279 StripByteCounts = 4
    $40,$01,$03,$00,$03,$00,$00,$00,$92,$00,$00,$00, // 320 ColorMap (3 words)
    $53,$01,$03,$00,$01,$00,$00,$00,$03,$00,$00,$00, // 339 SampleFormat = IEEEFloat
    0,0,0,0,
    0,0,0,0,0,0, 0,0,0,0,0,0,
    $ff,$ff,$ff,$ff                                  // NaN float pixel
  );

  { Valid 1x1 8-bit grayscale TIFF control }
  GoodTiff: array[0..122] of Byte = (
    $49,$49, 42,0, 8,0,0,0,
    9,0,
    $00,$01, 4,0, 1,0,0,0, 1,0,0,0,
    $01,$01, 4,0, 1,0,0,0, 1,0,0,0,
    $02,$01, 3,0, 1,0,0,0, 8,0,0,0,
    $03,$01, 3,0, 1,0,0,0, 1,0,0,0,
    $06,$01, 3,0, 1,0,0,0, 1,0,0,0,
    $11,$01, 4,0, 1,0,0,0, 122,0,0,0,
    $15,$01, 3,0, 1,0,0,0, 1,0,0,0,
    $16,$01, 4,0, 1,0,0,0, 1,0,0,0,
    $17,$01, 4,0, 1,0,0,0, 1,0,0,0,
    0,0,0,0,
    $42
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
  RunCase('BAD', BadTiff);
  RunCase('GOOD', GoodTiff);
end.
