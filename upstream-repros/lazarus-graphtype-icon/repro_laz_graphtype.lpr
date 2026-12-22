program repro_laz_graphtype;
{$mode objfpc}{$H+}
uses SysUtils, GraphType;
var
  r: TRawImage;
  bpl: PtrUInt;
begin
  WriteLn('SizeOf(Pointer)=', SizeOf(Pointer));
  r.Init;
  r.Description.Init_BPP32_B8G8R8A8_BIO_TTB(2, 2);
  try
    r.CreateData(True);
    WriteLn('valid_2x2: OK DataSize=', r.DataSize);
  finally
    r.FreeData;
  end;

  r.Init;
  r.Description.Init_BPP32_B8G8R8A8_BIO_TTB($08000001, 1);
  bpl := r.Description.BitsPerLine;
  WriteLn('line_08000001: BitsPerLine=', bpl);

  {$IF SizeOf(Pointer) = 8}
  r.Init;
  r.Description.Init_BPP32_B8G8R8A8_BIO_TTB($20000000, $40000000);
  try
    try
      r.CreateData(True);
      WriteLn('wrap_qword: NO_EXC DataSize=', r.DataSize, ' Data=', HexStr(r.Data));
    except
      on E: EOutOfMemory do
        WriteLn('wrap_qword: EXC ', E.ClassName, ': ', E.Message);
    end;
  finally
    r.FreeData;
  end;
  {$ELSE}
  r.Init;
  r.Description.Init_BPP32_B8G8R8A8_BIO_TTB($08000001, 1);
  try
    try
      r.CreateData(True);
      WriteLn('wrap_i386: NO_EXC DataSize=', r.DataSize, ' Data=', HexStr(r.Data));
    except
      on E: EOutOfMemory do
        WriteLn('wrap_i386: EXC ', E.ClassName, ': ', E.Message);
    end;
  finally
    r.FreeData;
  end;
  {$ENDIF}
end.
