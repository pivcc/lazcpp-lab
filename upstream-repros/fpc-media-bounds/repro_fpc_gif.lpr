program repro_fpc_gif;
{$mode objfpc}{$H+}
uses SysUtils, Classes, FPImage, FPReadGIF;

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
  if FCalls = 1 then
    WriteLn('  px(', x, ',', y, ')=(', IntToHex(Value.red, 4), ',', IntToHex(Value.green, 4), ',', IntToHex(Value.blue, 4), ')');
end;
function TDummyImg.GetInternalColor(x, y: integer): TFPColor; begin Result := colTransparent; end;
procedure TDummyImg.SetInternalPixel(x, y: integer; Value: integer); begin Inc(FCalls); end;
function TDummyImg.GetInternalPixel(x, y: integer): integer; begin Result := 0; end;

// Simulates a stream whose Read() returns 0 while Position < Size (short-read / non-seekable).
type
  TShortReadStream = class(TStream)
  private
    FData: array of Byte;
    FPos: Int64;
    FDeclaredSize: Int64;
  protected
    function GetSize: Int64; override;
  public
    constructor Create(const ABytes: array of Byte; ADeclaredSize: Int64);
    function Read(var Buffer; Count: LongInt): LongInt; override;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override;
  end;

constructor TShortReadStream.Create(const ABytes: array of Byte; ADeclaredSize: Int64);
var i: SizeInt;
begin
  inherited Create;
  SetLength(FData, Length(ABytes));
  for i := 0 to High(ABytes) do FData[i] := ABytes[i];
  FPos := 0;
  FDeclaredSize := ADeclaredSize;
end;

function TShortReadStream.GetSize: Int64;
begin
  Result := FDeclaredSize;
end;

function TShortReadStream.Read(var Buffer; Count: LongInt): LongInt;
var avail: Int64;
begin
  if (Count <= 0) or (FPos >= Length(FData)) then Exit(0);
  avail := Length(FData) - FPos;
  if Count > avail then Result := avail else Result := Count;
  Move(FData[FPos], Buffer, Result);
  Inc(FPos, Result);
end;

function TShortReadStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
begin
  case Origin of
    soBeginning: FPos := Offset;
    soCurrent:   Inc(FPos, Offset);
    soEnd:       FPos := FDeclaredSize + Offset;
  end;
  if FPos < 0 then FPos := 0;
  Result := FPos;
end;

const
  ValidGif: array[0..34] of Byte = (
    Ord('G'),Ord('I'),Ord('F'),Ord('8'),Ord('9'),Ord('a'),
    1,0, 1,0, $80,0,0,
    $FF,0,0, 0,0,0,
    $2C, 0,0, 0,0, 1,0, 1,0, 0,
    2, 2, $44, $01, 0, $3B
  );

procedure RunCut(const labelStr: string; cutLen: SizeInt);
var ms: TMemoryStream; img: TDummyImg; rdr: TFPReaderGif;
begin
  ms := TMemoryStream.Create;
  img := TDummyImg.Create(0, 0);
  rdr := TFPReaderGif.Create;
  try
    ms.WriteBuffer(ValidGif[0], cutLen);
    ms.Position := 0;
    try
      img.LoadFromStream(ms, rdr);
      WriteLn(labelStr, ': OK len=', cutLen, ' W=', img.Width, ' H=', img.Height, ' FCalls=', img.FCalls);
    except
      on E: Exception do
        WriteLn(labelStr, ': EXC ', E.ClassName, ': ', E.Message, ' (len=', cutLen, ')');
    end;
  finally
    rdr.Free; img.Free; ms.Free;
  end;
end;

procedure RunShortReadLoop;
const HeaderOnly: array[0..12] of Byte = (
  Ord('G'),Ord('I'),Ord('F'),Ord('8'),Ord('9'),Ord('a'),
  1,0, 1,0, $00,0,0
);
var st: TShortReadStream; img: TDummyImg; rdr: TFPReaderGif; sz: TPoint;
begin
  // Test InternalSize and LoadFromStream when Read() returns 0 while Position < Size.
  st := TShortReadStream.Create(HeaderOnly, 100);
  try
    sz := TFPReaderGif.ImageSize(st);
    WriteLn('short_internal_size: DONE x=', sz.X, ' y=', sz.Y);
  finally
    st.Free;
  end;

  st := TShortReadStream.Create(HeaderOnly, 100);
  img := TDummyImg.Create(0, 0);
  rdr := TFPReaderGif.Create;
  try
    try
      img.LoadFromStream(st, rdr);
      WriteLn('short_skipblock: DONE W=', img.Width, ' H=', img.Height);
    except
      on E: Exception do
        WriteLn('short_skipblock: EXC ', E.ClassName, ': ', E.Message);
    end;
  finally
    rdr.Free; img.Free; st.Free;
  end;
end;

var mode: string;
begin
  mode := ParamStr(1);
  if mode = 'short_loop' then
    RunShortReadLoop
  else if mode = '35' then RunCut('gif_35b', 35)
  else if mode = '30' then RunCut('gif_30b', 30)
  else if mode = '26' then RunCut('gif_26b', 26)
  else if mode = '14' then RunCut('gif_14b', 14)
  else if mode = '4'  then RunCut('gif_4b', 4)
  else begin
    WriteLn('Usage: repro_fpc_gif <35|30|26|14|4|short_loop>');
    Halt(2);
  end;
end.
