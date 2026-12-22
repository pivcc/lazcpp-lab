program repro_laz_icon;
{$mode objfpc}{$H+}
uses SysUtils, Classes, Graphics, Interfaces;

procedure PutU16LE(ms: TMemoryStream; v: Word);
var b: array[0..1] of Byte;
begin b[0] := v and $FF; b[1] := (v shr 8) and $FF; ms.WriteBuffer(b, 2); end;
procedure PutU32LE(ms: TMemoryStream; v: DWord);
var b: array[0..3] of Byte;
begin b[0] := v and $FF; b[1] := (v shr 8) and $FF; b[2] := (v shr 16) and $FF; b[3] := (v shr 24) and $FF; ms.WriteBuffer(b, 4); end;

procedure TestIco(const tag: string; ms: TMemoryStream);
var ic: TIcon;
begin
  ms.Position := 0;
  ic := TIcon.Create;
  try
    try
      ic.LoadFromStream(ms);
      WriteLn(tag, ': OK size=', ms.Size, ' count=', ic.Count, ' W=', ic.Width, ' H=', ic.Height);
    except
      on E: Exception do
        WriteLn(tag, ': EXC ', E.ClassName, ': ', E.Message, ' (size=', ms.Size, ')');
    end;
  finally
    ic.Free;
  end;
end;

var ms: TMemoryStream; mode: string;
begin
  mode := ParamStr(1);
  ms := TMemoryStream.Create;
  try
    if mode = 'valid' then begin
      PutU16LE(ms, 0); PutU16LE(ms, 1); PutU16LE(ms, 1);
      ms.WriteByte(1); ms.WriteByte(1); ms.WriteByte(0); ms.WriteByte(0);
      PutU16LE(ms, 1); PutU16LE(ms, 32); PutU32LE(ms, 48); PutU32LE(ms, 22);
      PutU32LE(ms, 40); PutU32LE(ms, 1); PutU32LE(ms, 2);
      PutU16LE(ms, 1); PutU16LE(ms, 32); PutU32LE(ms, 0); PutU32LE(ms, 8);
      PutU32LE(ms, 0); PutU32LE(ms, 0); PutU32LE(ms, 0); PutU32LE(ms, 0);
      PutU32LE(ms, $FFFF0000); PutU32LE(ms, 0);
      TestIco('ico_valid_1x1', ms);
    end else if mode = 'trunc4' then begin
      // 4 bytes < SizeOf(TIconHeader)=6 -> uninitialized Header.idCount!
      PutU16LE(ms, 0); PutU16LE(ms, 1);
      TestIco('ico_trunc4_uninit_hdr', ms);
    end else if mode = 'trunc6' then begin
      // 6 bytes valid header (idCount=1), no dir entry -> seeks to offset 0, mis-routes to DIB
      PutU16LE(ms, 0); PutU16LE(ms, 1); PutU16LE(ms, 1);
      TestIco('ico_trunc6_misroute', ms);
    end else if mode = 'pngsig_eof' then begin
      // 22 bytes valid header + entry with bWidth=0,bHeight=0, dwImageOffset=22 (EOF) -> uninit PNGSig
      PutU16LE(ms, 0); PutU16LE(ms, 1); PutU16LE(ms, 1);
      ms.WriteByte(0); ms.WriteByte(0); ms.WriteByte(0); ms.WriteByte(0);
      PutU16LE(ms, 1); PutU16LE(ms, 32); PutU32LE(ms, 40); PutU32LE(ms, 22);
      TestIco('ico_pngsig_eof_22b', ms);
    end else if mode = 'bad_offset' then begin
      // 22 bytes valid header + dwImageOffset past EOF (no bounds check)
      PutU16LE(ms, 0); PutU16LE(ms, 1); PutU16LE(ms, 1);
      ms.WriteByte(16); ms.WriteByte(16); ms.WriteByte(0); ms.WriteByte(0);
      PutU16LE(ms, 1); PutU16LE(ms, 32); PutU32LE(ms, 40); PutU32LE(ms, $7FFFFFF0);
      TestIco('ico_bad_offset_22b', ms);
    end else if mode = 'count_max' then begin
      // 6 bytes valid header with idCount=65535 (no file-size check before SetLength + loop!)
      PutU16LE(ms, 0); PutU16LE(ms, 1); PutU16LE(ms, $FFFF);
      TestIco('ico_count_65535_6b', ms);
    end;
  finally
    ms.Free;
  end;
end.
