program repro_tiff_palette_uninit;
{$mode objfpc}{$H+}
uses
  {$IFDEF USE_CMEM}cmem,{$ENDIF}
  SysUtils, Classes, FPImage, FPReadTIFF;

{ Minimal 114-byte baseline TIFF (II 42): StripOffsets Count=0 causes
  LoadImageFromStream to raise ETiffError BEFORE ReadImageSampleProperties
  runs. Because PaletteValues is never initialized to nil before the
  try..finally block in LoadImageFromStream (fpreadtiff.pas:2138-2142),
  line 2287 calls ReAllocMem(PaletteValues, 0) on uninitialized stack data. }
const
  BadTiff: array[0..113] of Byte = (
    $49,$49, 42,0, 8,0,0,0,
    8,0,
    $00,$01, 4,0, 1,0,0,0, 1,0,0,0,   // 256 ImageWidth = 1
    $01,$01, 4,0, 1,0,0,0, 1,0,0,0,   // 257 ImageLength = 1
    $02,$01, 3,0, 1,0,0,0, 8,0,0,0,   // 258 BitsPerSample = 8
    $03,$01, 3,0, 1,0,0,0, 1,0,0,0,   // 259 Compression = none
    $06,$01, 3,0, 1,0,0,0, 1,0,0,0,   // 262 Photometric = BlackIsZero
    $11,$01, 4,0, 0,0,0,0, 0,0,0,0,   // 273 StripOffsets Count=0
    $16,$01, 4,0, 1,0,0,0, 1,0,0,0,   // 278 RowsPerStrip = 1
    $17,$01, 4,0, 1,0,0,0, 1,0,0,0,   // 279 StripByteCounts = 1
    0,0,0,0,
    0,0,0,0
  );

  { Valid 1x1 8-bit grayscale TIFF control }
  GoodTiff: array[0..122] of Byte = (
    $49,$49, 42,0, 8,0,0,0,
    9,0,
    $00,$01, 4,0, 1,0,0,0, 1,0,0,0,   // 256 Width = 1
    $01,$01, 4,0, 1,0,0,0, 1,0,0,0,   // 257 Height = 1
    $02,$01, 3,0, 1,0,0,0, 8,0,0,0,   // 258 BitsPerSample = 8
    $03,$01, 3,0, 1,0,0,0, 1,0,0,0,   // 259 Compression = none
    $06,$01, 3,0, 1,0,0,0, 1,0,0,0,   // 262 Photometric = BlackIsZero
    $11,$01, 4,0, 1,0,0,0, 122,0,0,0, // 273 StripOffsets = 122
    $15,$01, 3,0, 1,0,0,0, 1,0,0,0,   // 277 SamplesPerPixel = 1
    $16,$01, 4,0, 1,0,0,0, 1,0,0,0,   // 278 RowsPerStrip = 1
    $17,$01, 4,0, 1,0,0,0, 1,0,0,0,   // 279 StripByteCounts = 1
    0,0,0,0,
    $42
  );

procedure DirtyStack;
var
  Buf: array[0..127] of PtrUInt;
  I: Integer;
begin
  for I := 0 to High(Buf) do
    Buf[I] := $DEADBEEF;
  if Buf[0] = 0 then
    WriteLn(Buf[1]);
end;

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
  DirtyStack;
  RunCase('BAD', BadTiff);
  RunCase('GOOD', GoodTiff);
end.
