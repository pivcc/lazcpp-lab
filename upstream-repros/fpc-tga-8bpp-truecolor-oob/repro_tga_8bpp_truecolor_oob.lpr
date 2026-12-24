program repro_tga_8bpp_truecolor_oob;
{$mode objfpc}{$H+}
uses
  {$IFDEF USE_CMEM}cmem,{$ENDIF}
  SysUtils, Classes, FPImage, FPReadTGA;

{ Minimal 82-byte 64x1 8bpp uncompressed truecolor TGA (ImgType=2, PixelSize=8).
  TFPReaderTarga.AnalyzeHeader (fpreadtga.pp:139-140) allocates only 1 * 64 = 64 bytes
  for FScanLine, while WriteScanLine (fpreadtga.pp:329-336, 354) shares the 8/16-bit
  case and reads 2 bytes per pixel (reading past the end of FScanLine).
  With an all-zero pixel payload, any non-zero pixel is read out of bounds. }
var
  BadTga: array[0..81] of Byte;
  GoodTga: array[0..65] of Byte;

procedure InitSamples;
begin
  FillChar(BadTga, SizeOf(BadTga), 0);
  BadTga[2] := 2;    // TARGA_TRUECOLOR_IMAGE
  BadTga[12] := 64;  // Width = 64
  BadTga[14] := 1;   // Height = 1
  BadTga[16] := 8;   // PixelSize = 8 (invalid for truecolor; allocates 64 B, reads 128 B)

  FillChar(GoodTga, SizeOf(GoodTga), 0);
  GoodTga[2] := 2;   // TARGA_TRUECOLOR_IMAGE
  GoodTga[12] := 16; // Width = 16
  GoodTga[14] := 1;  // Height = 1
  GoodTga[16] := 24; // PixelSize = 24 (16 * 3 = 48 B)
end;

procedure RunCase(const LabelStr: string; const Data: array of Byte);
var
  MS: TMemoryStream;
  Img: TFPMemoryImage;
  R: TFPReaderTarga;
  X, NonZero: Integer;
  C: TFPColor;
begin
  MS := TMemoryStream.Create;
  Img := TFPMemoryImage.Create(0, 0);
  R := TFPReaderTarga.Create;
  try
    MS.WriteBuffer(Data[0], Length(Data));
    MS.Position := 0;
    try
      Img.LoadFromStream(MS, R);
      NonZero := 0;
      if Img.Height > 0 then
        for X := 0 to Img.Width - 1 do
        begin
          C := Img.Colors[X, 0];
          if (C.Red <> 0) or (C.Green <> 0) or (C.Blue <> 0) then
            Inc(NonZero);
        end;
      WriteLn(LabelStr, ': OK ', Img.Width, 'x', Img.Height, ' nonzero_row0=', NonZero);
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
  InitSamples;
  RunCase('BAD', BadTga);
  RunCase('GOOD', GoodTga);
end.
