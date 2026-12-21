program repro_bmp_dib;
{$mode objfpc}{$H+}
uses
  Interfaces, Forms, Graphics, IntfGraphics, Classes, SysUtils;

procedure PutU16(var B: array of Byte; Off: Integer; V: Word);
begin
  B[Off] := V and $FF;
  B[Off + 1] := (V shr 8) and $FF;
end;

procedure PutU32(var B: array of Byte; Off: Integer; V: LongWord);
begin
  B[Off] := V and $FF;
  B[Off + 1] := (V shr 8) and $FF;
  B[Off + 2] := (V shr 16) and $FF;
  B[Off + 3] := (V shr 24) and $FF;
end;

procedure TestCase(const LabelStr: string; W, H: LongWord; Bpp: Word; ClrUsed: LongWord);
var
  Buf: array[0..69] of Byte;
  MS: TMemoryStream;
  Pic: TPicture;
begin
  FillChar(Buf, SizeOf(Buf), 0);
  Buf[0] := Ord('B'); Buf[1] := Ord('M');
  PutU32(Buf, 2, 70);
  PutU32(Buf, 10, 54);
  PutU32(Buf, 14, 40);
  PutU32(Buf, 18, W);
  PutU32(Buf, 22, H);
  PutU16(Buf, 26, 1);
  PutU16(Buf, 28, Bpp);
  PutU32(Buf, 34, 16);
  PutU32(Buf, 38, 2835);
  PutU32(Buf, 42, 2835);
  PutU32(Buf, 46, ClrUsed);

  MS := TMemoryStream.Create;
  Pic := TPicture.Create;
  try
    MS.WriteBuffer(Buf[0], SizeOf(Buf));
    MS.Position := 0;
    try
      Pic.LoadFromStream(MS);
      Writeln(LabelStr, ': LOADED ', Pic.Width, 'x', Pic.Height);
    except
      on E: Exception do
        Writeln(LabelStr, ': EXCEPTION ', E.ClassName, ': ', E.Message);
    end;
  finally
    Pic.Free;
    MS.Free;
  end;
end;

var
  Mode: string;
begin
  Mode := '';
  if ParamCount >= 1 then Mode := ParamStr(1);
  Application.Initialize;
  if Mode = 'minh' then
    TestCase('LAB24_INT32_MIN', 2, $80000000, 24, 0)
  else if Mode = 'clrused' then
    TestCase('LAB24_CLRUSED_99999', 2, 2, 1, 99999)
  else if Mode = 'oom' then
    TestCase('LAB24_OOM_2x1191182338', 2, 1191182338, 24, 0)
  else
  begin
    Writeln('Usage: repro_bmp_dib minh|clrused|oom');
    Halt(2);
  end;
end.
