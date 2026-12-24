program repro_pcx_bytesperline_oob;
{$mode objfpc}{$H+}
uses
  SysUtils, Classes, FPImage, FPReadPCX;

{ 152-byte PCX caught by lazcpp-lab fuzz_fcl_image_criot (PCX_EAccessViolation):
  Width = 59908 (XMax = $EA03), ColorPlanes = 3, BitsPerPixel = 8, BytesPerLine = 4.
  AnalyzeHeader (fpreadpcx.pas:175-176) allocates only BytesPerLine * ColorPlanes = 12 bytes,
  then WriteScanLine (fpreadpcx.pas:327-333) reads P[col + Z2 * 2] up to index 59,915. }
var
  BadPcx: array[0..151] of Byte;
  GoodPcx: array[0..151] of Byte;

procedure InitSamples;
begin
  FillChar(BadPcx, SizeOf(BadPcx), 0);
  BadPcx[0] := $0A;
  BadPcx[1] := 5;
  BadPcx[2] := 1;
  BadPcx[3] := 8;
  BadPcx[8] := $03;  // XMax = $EA03 = 59907 (Width = 59908)
  BadPcx[9] := $EA;
  BadPcx[10] := 1;   // YMax = 1 (Height = 2)
  BadPcx[12] := 72;
  BadPcx[14] := 72;
  BadPcx[65] := 3;   // ColorPlanes = 3
  BadPcx[66] := 4;   // BytesPerLine = 4 (far smaller than Width = 59908!)
  BadPcx[68] := 1;   // PaletteType = 1

  FillChar(GoodPcx, SizeOf(GoodPcx), 0);
  GoodPcx[0] := $0A;
  GoodPcx[1] := 5;
  GoodPcx[2] := 1;
  GoodPcx[3] := 8;
  GoodPcx[8] := 3;   // Width = 4
  GoodPcx[10] := 1;  // Height = 2
  GoodPcx[12] := 72;
  GoodPcx[14] := 72;
  GoodPcx[65] := 3;
  GoodPcx[66] := 4;
  GoodPcx[68] := 1;
end;

procedure RunCase(const LabelStr: string; const Data: array of Byte);
var
  MS: TMemoryStream;
  Img: TFPMemoryImage;
  R: TFPReaderPCX;
  X, NonZero: Integer;
  C: TFPColor;
begin
  MS := TMemoryStream.Create;
  Img := TFPMemoryImage.Create(0, 0);
  R := TFPReaderPCX.Create;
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
  RunCase('BAD', BadPcx);
  RunCase('GOOD', GoodPcx);
end.
