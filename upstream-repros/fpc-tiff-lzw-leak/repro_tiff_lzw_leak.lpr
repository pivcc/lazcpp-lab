program repro_tiff_lzw_leak;
{$mode objfpc}{$H+}
uses
  SysUtils, Classes, FPImage, FPReadTIFF;

{ Minimal 144-byte TIFF with Compression=5 (LZW) and invalid LZW code stream.
  DecompressLZW (fpreadtiff.pas:2903, 2948-2950) allocates NewBuffer before
  try..finally, and the finally block only calls ClearTable without freeing
  NewBuffer when an exception is raised (leaks 32 bytes per call on this sample). }
const
  BadTiff: array[0..143] of Byte = (
    $49,$49,$2a,$00,$08,$00,$00,$00,$09,$00,
    $00,$01,$04,$00,$01,$00,$00,$00,$04,$00,$00,$00, // 256 Width = 4
    $01,$01,$04,$00,$01,$00,$00,$00,$02,$00,$00,$00, // 257 Height = 2
    $02,$01,$03,$00,$03,$00,$00,$00,$7a,$00,$00,$00, // 258 BitsPerSample = 8,8,8
    $03,$01,$03,$00,$01,$00,$00,$00,$05,$00,$00,$00, // 259 Compression = LZW
    $06,$01,$03,$00,$01,$00,$00,$00,$02,$00,$00,$00, // 262 Photometric = RGB
    $11,$01,$04,$00,$01,$00,$00,$00,$80,$00,$00,$00, // 273 StripOffsets = 128
    $15,$01,$03,$00,$01,$00,$00,$00,$03,$00,$00,$00, // 277 SamplesPerPixel = 3
    $16,$01,$04,$00,$01,$00,$00,$00,$02,$00,$00,$00, // 278 RowsPerStrip = 2
    $17,$01,$04,$00,$01,$00,$00,$00,$10,$00,$00,$00, // 279 StripByteCounts = 16
    0,0,0,0,
    $08,$00,$08,$00,$08,$00,
    $80,$40,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00 // two 9-bit ClearCodes (256, 256)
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
