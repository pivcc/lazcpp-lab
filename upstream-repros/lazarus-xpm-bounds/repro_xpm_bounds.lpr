program repro_xpm_bounds;
{$mode objfpc}{$H+}
uses
  SysUtils, Classes, FPImage, IntfGraphics;

procedure RunCase(const Name: string; const Data: AnsiString);
var
  MS: TMemoryStream;
  Img: TLazIntfImage;
  R: TLazReaderXPM;
  T0, Dt: QWord;
begin
  MS := TMemoryStream.Create;
  Img := TLazIntfImage.Create(0, 0);
  R := TLazReaderXPM.Create;
  try
    if Length(Data) > 0 then
      MS.WriteBuffer(Data[1], Length(Data));
    MS.Position := 0;
    T0 := GetTickCount64;
    try
      Img.LoadFromStream(MS, R);
      Dt := GetTickCount64 - T0;
      WriteLn(Name, ': OK ', Img.Width, 'x', Img.Height, ' ms=', Dt);
    except
      on E: Exception do
      begin
        Dt := GetTickCount64 - T0;
        WriteLn(Name, ': ', E.ClassName, ': ', E.Message, ' ms=', Dt);
        DumpExceptionBackTrace(Output);
      end;
    end;
  finally
    R.Free;
    Img.Free;
    MS.Free;
  end;
  Flush(Output);
end;

begin
  // 1a. Huge FCharsPerPixel = INT32_MAX: ~8 GB IntArray alloc stall + ReadPos wrap
  RunCase('poc1_hang_oob',
    '/* XPM */'#10'"1 1 1 2147483647",'#10'"a c #000000",'#10'"a"'#10);

  // 1b. Unvalidated FCharsPerPixel = 50000000: 50 MB OOB heap read (EAccessViolation)
  RunCase('poc1_50m_oob',
    '/* XPM */'#10'"1 1 1 50000000",'#10'"a c #000000",'#10'"a"'#10);

  // 1c. ReadNumber 32-bit signed overflow -> negative FCharsPerPixel -> ERangeError
  RunCase('poc1_neg100_overflow',
    '/* XPM */'#10'"1 1 1 4294967196",'#10'"a c #000000",'#10'"a"'#10);

  // 2. FColorCount = 0 -> FPixelToColorTree = nil deref in ReadPixels
  RunCase('poc2_nil_deref',
    '/* XPM */'#10'"1 1 0 1",'#10'"a"'#10);

  // 3. Duplicate palette keys overwrite tree node without freeing previous entry
  RunCase('poc3_dup_key_leak',
    '/* XPM */'#10'"1 1 5 1",'#10
    + '"a c #000000",'#10'"a c #111111",'#10'"a c #222222",'#10
    + '"a c #333333",'#10'"a c #444444",'#10'"a"'#10);

  // Control: valid 2x2 2-color XPM must continue to decode cleanly
  RunCase('valid_2x2',
    '/* XPM */'#10'static char *x[] = {'#10'"2 2 2 1",'#10
    + '". c #000000",'#10'"# c #FFFFFF",'#10'".#",'#10'"#."};'#10);
end.
