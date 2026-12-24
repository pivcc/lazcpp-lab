program repro_bmp_setupread_leak;
{$mode objfpc}{$H+}
uses SysUtils, Classes, FPImage, FPReadBMP;
var
  R: TFPReaderBMP;
  Img: TFPMemoryImage;
  MS: TMemoryStream;
  Bad: array[0..63] of Byte;
  I: Integer;
begin
  FillChar(Bad, SizeOf(Bad), 0);
  Bad[0] := Ord('B'); Bad[1] := Ord('M');
  Bad[10] := 54; Bad[14] := 40;
  Bad[18] := 4;  Bad[22] := 2; // 4x2
  Bad[26] := 1;  Bad[28] := 8; // 8bpp -> nPalette=256 (FPalette=2048B), truncated palette
  R := TFPReaderBMP.Create;
  Img := TFPMemoryImage.Create(0, 0);
  MS := TMemoryStream.Create;
  try
    for I := 1 to 10 do
    begin
      MS.Clear; MS.WriteBuffer(Bad[0], SizeOf(Bad)); MS.Position := 0;
      try Img.LoadFromStream(MS, R); except on E: Exception do ; end;
    end;
  finally
    MS.Free;
    Img.Free;
    R.Free;
  end;
  WriteLn('DONE');
end.
