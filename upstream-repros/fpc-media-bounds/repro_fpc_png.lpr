program repro_fpc_png;
{$mode objfpc}{$H+}
uses SysUtils, Classes, FPImage, FPReadPNG;

type
  TDummyImg = class(TFPCustomImage)
  public
    FCalls: Int64;
  protected
    procedure SetInternalColor(x, y: integer; const Value: TFPColor); override;
    function GetInternalColor(x, y: integer): TFPColor; override;
    procedure SetInternalPixel(x, y: integer; Value: integer); override;
    function GetInternalPixel(x, y: integer): integer; override;
  end;

procedure TDummyImg.SetInternalColor(x, y: integer; const Value: TFPColor);
begin
  Inc(FCalls);
  if FCalls <= 2 then
    WriteLn('  px(', x, ',', y, ')=(', IntToHex(Value.red, 4), ',', IntToHex(Value.green, 4), ',', IntToHex(Value.blue, 4), ')');
end;
function TDummyImg.GetInternalColor(x, y: integer): TFPColor; begin Result := colTransparent; end;
procedure TDummyImg.SetInternalPixel(x, y: integer; Value: integer); begin Inc(FCalls); end;
function TDummyImg.GetInternalPixel(x, y: integer): integer; begin Result := 0; end;

procedure DirtyStack(fillByte: Byte);
var buf: array[0..8191] of Byte;
begin
  FillChar(buf, SizeOf(buf), fillByte);
  if buf[0] = 99 then WriteLn('');
end;

procedure PutU32BE(ms: TMemoryStream; v: DWord);
var b: array[0..3] of Byte;
begin
  b[0] := (v shr 24) and $FF; b[1] := (v shr 16) and $FF;
  b[2] := (v shr 8) and $FF;  b[3] := v and $FF;
  ms.WriteBuffer(b, 4);
end;

function CalcCRC(const data: array of Byte; len: SizeInt): DWord;
var i, k: SizeInt; c: DWord;
begin
  c := $FFFFFFFF;
  for i := 0 to len - 1 do begin
    c := c xor data[i];
    for k := 0 to 7 do
      if (c and 1) <> 0 then c := (c shr 1) xor $EDB88320 else c := c shr 1;
  end;
  Result := c xor $FFFFFFFF;
end;

function CalcAdler(const data: array of Byte): DWord;
var i: SizeInt; s1, s2: DWord;
begin
  s1 := 1; s2 := 0;
  for i := 0 to High(data) do begin
    s1 := (s1 + data[i]) mod 65521;
    s2 := (s2 + s1) mod 65521;
  end;
  Result := (s2 shl 16) or s1;
end;

procedure WriteChunk(ms: TMemoryStream; const typ: array of Byte; const payload: array of Byte);
var buf: array of Byte; i: SizeInt; len: DWord;
begin
  len := Length(payload);
  PutU32BE(ms, len);
  SetLength(buf, 4 + len);
  for i := 0 to 3 do buf[i] := typ[i];
  for i := 0 to len - 1 do buf[4 + i] := payload[i];
  ms.WriteBuffer(buf[0], Length(buf));
  PutU32BE(ms, CalcCRC(buf, Length(buf)));
end;

procedure BuildPng(ms: TMemoryStream; w, h: DWord; const scan: array of Byte);
const
  Sig: array[0..7] of Byte = ($89,$50,$4E,$47,$0D,$0A,$1A,$0A);
  tIHDR: array[0..3] of Byte = (Ord('I'),Ord('H'),Ord('D'),Ord('R'));
  tIDAT: array[0..3] of Byte = (Ord('I'),Ord('D'),Ord('A'),Ord('T'));
  tIEND: array[0..3] of Byte = (Ord('I'),Ord('E'),Ord('N'),Ord('D'));
var
  ihdr: array[0..12] of Byte;
  z: array of Byte;
  ad: DWord;
  n: Word;
begin
  ms.WriteBuffer(Sig, 8);
  ihdr[0] := (w shr 24) and $FF; ihdr[1] := (w shr 16) and $FF; ihdr[2] := (w shr 8) and $FF; ihdr[3] := w and $FF;
  ihdr[4] := (h shr 24) and $FF; ihdr[5] := (h shr 16) and $FF; ihdr[6] := (h shr 8) and $FF; ihdr[7] := h and $FF;
  ihdr[8] := 16; ihdr[9] := 6; ihdr[10] := 0; ihdr[11] := 0; ihdr[12] := 0;
  WriteChunk(ms, tIHDR, ihdr);
  n := Length(scan);
  SetLength(z, 2 + 1 + 4 + n + 4);
  z[0] := $78; z[1] := $01; z[2] := $01;
  z[3] := n and $FF; z[4] := (n shr 8) and $FF;
  z[5] := (not n) and $FF; z[6] := ((not n) shr 8) and $FF;
  Move(scan[0], z[7], n);
  ad := CalcAdler(scan);
  z[7+n] := (ad shr 24) and $FF; z[8+n] := (ad shr 16) and $FF;
  z[9+n] := (ad shr 8) and $FF; z[10+n] := ad and $FF;
  WriteChunk(ms, tIDAT, z);
  WriteChunk(ms, tIEND, []);
  ms.Position := 0;
end;

procedure RunStream(const labelStr: string; ms: TMemoryStream; dirty: Boolean; fillB: Byte);
var img: TDummyImg; rdr: TFPReaderPNG;
begin
  ms.Position := 0;
  img := TDummyImg.Create(0, 0);
  rdr := TFPReaderPNG.Create;
  try
    if dirty then DirtyStack(fillB);
    try
      img.LoadFromStream(ms, rdr);
      WriteLn(labelStr, ': OK size=', ms.Size, ' FCalls=', img.FCalls);
    except
      on E: Exception do
        WriteLn(labelStr, ': EXC ', E.ClassName, ': ', E.Message, ' (size=', ms.Size, ' FCalls=', img.FCalls, ')');
    end;
  finally
    rdr.Free; img.Free;
  end;
end;

const
  Sig8: array[0..7] of Byte = ($89,$50,$4E,$47,$0D,$0A,$1A,$0A);
var
  ms: TMemoryStream;
  mode: string;
begin
  mode := ParamStr(1);
  ms := TMemoryStream.Create;
  try
    if mode = 'valid' then begin
      BuildPng(ms, 1, 1, [0, $FF,$FF, 0,0, 0,0, $FF,$FF]);
      RunStream('valid_1x1', ms, False, 0);
    end else if mode = 'wrap' then begin
      BuildPng(ms, $20000001, 1, [0, 0,0, 0,0, 0,0, 0,0]);
      RunStream('wrap_68b', ms, False, 0);
    end else if mode = 'trunc8_clean' then begin
      ms.WriteBuffer(Sig8, 8);
      RunStream('trunc_8b_clean', ms, False, 0);
    end else if mode = 'trunc8_dirty' then begin
      ms.WriteBuffer(Sig8, 8);
      RunStream('trunc_8b_dirty', ms, True, $44);
    end else begin
      WriteLn('Usage: repro_fpc_png <valid|wrap|trunc8_clean|trunc8_dirty>');
      Halt(2);
    end;
  finally
    ms.Free;
  end;
end.
