program repro_bmp_rle_delta;
{$mode objfpc}{$H+}
uses
  Classes, SysUtils, FPImage, FPReadBMP;

procedure WriteU16(S: TStream; V: Word);
begin
  V := NtoLE(V);
  S.WriteBuffer(V, 2);
end;

procedure WriteU32(S: TStream; V: LongWord);
begin
  V := NtoLE(V);
  S.WriteBuffer(V, 4);
end;

procedure WriteI32(S: TStream; V: LongInt);
begin
  V := NtoLE(V);
  S.WriteBuffer(V, 4);
end;

function MakeRleBmp(Comp: LongWord; Bpp: Word; W, H: LongInt; const Data: array of Byte): TMemoryStream;
var
  Off, Sz: LongWord;
  I: Integer;
begin
  Result := TMemoryStream.Create;
  Off := 14 + 40 + (1 shl Bpp) * 4;
  Sz := Off + Length(Data);
  WriteU16(Result, $4D42);
  WriteU32(Result, Sz);
  WriteU32(Result, 0);
  WriteU32(Result, Off);
  WriteU32(Result, 40);
  WriteI32(Result, W);
  WriteI32(Result, H);
  WriteU16(Result, 1);
  WriteU16(Result, Bpp);
  WriteU32(Result, Comp);
  WriteU32(Result, Length(Data));
  WriteI32(Result, 0);
  WriteI32(Result, 0);
  WriteU32(Result, 0);
  WriteU32(Result, 0);
  for I := 0 to (1 shl Bpp) - 1 do
    WriteU32(Result, LongWord(I));
  if Length(Data) > 0 then
    Result.WriteBuffer(Data[0], Length(Data));
  Result.Position := 0;
end;

function MakeChain(N: Integer): TBytes;
var
  I: Integer;
begin
  Result := nil;
  SetLength(Result, N * 4 + 2);
  for I := 0 to N - 1 do
  begin
    Result[I * 4 + 0] := $00;
    Result[I * 4 + 1] := $02;
    Result[I * 4 + 2] := $FF;
    Result[I * 4 + 3] := $00;
  end;
  Result[N * 4 + 0] := $00;
  Result[N * 4 + 1] := $01;
end;

procedure RunCase(const Name: string; S: TStream);
var
  Img: TFPMemoryImage;
  R: TFPReaderBMP;
begin
  Img := TFPMemoryImage.Create(0, 0);
  R := TFPReaderBMP.Create;
  try
    Write(Name, ': ');
    Flush(Output);
    try
      Img.LoadFromStream(S, R);
      Writeln('OK ', Img.Width, 'x', Img.Height);
    except
      on E: Exception do
        Writeln(E.ClassName, ': ', E.Message);
    end;
  finally
    R.Free;
    Img.Free;
    S.Free;
  end;
end;

var
  Mode: string;
  Chain: TBytes;
begin
  Mode := ParamStr(1);
  if Mode = 'valid_rle8' then
    // 4x2 RLE8: row 1 has run(1,5) + delta(2,0) + run(1,9) + EOL; row 0 has abs(2:3,4) + EOB
    RunCase(Mode, MakeRleBmp(1, 8, 4, 2, [
      $01, $05, $00, $02, $02, $00, $01, $09, $00, $00,
      $00, $02, $03, $04, $00, $01
    ]))
  else if Mode = 'valid_rle4' then
    // 4x2 RLE4: row 1 has run(1,$55) + delta(2,0) + run(1,$99) + EOL; row 0 has abs(3:$12,$30) + pad + EOB
    RunCase(Mode, MakeRleBmp(2, 4, 4, 2, [
      $01, $55, $00, $02, $02, $00, $01, $99, $00, $00,
      $00, $03, $12, $30, $00, $01
    ]))
  else if Mode = 'rle8_delta_oob' then
    RunCase(Mode, MakeRleBmp(1, 8, 1, 1, [$00, $02, $FF, $00, $00, $01]))
  else if Mode = 'rle4_delta_oob' then
    RunCase(Mode, MakeRleBmp(2, 4, 1, 1, [$00, $02, $FF, $00, $00, $01]))
  else if Mode = 'rle8_delta_chain' then
  begin
    Chain := MakeChain(16);
    RunCase(Mode, MakeRleBmp(1, 8, 1, 1, Chain));
  end
  else if Mode = 'rle4_delta_chain' then
  begin
    Chain := MakeChain(16);
    RunCase(Mode, MakeRleBmp(2, 4, 1, 1, Chain));
  end
  else
  begin
    Writeln('Usage: repro_bmp_rle_delta valid_rle8|valid_rle4|rle8_delta_oob|rle4_delta_oob|rle8_delta_chain|rle4_delta_chain');
    Halt(2);
  end;
end.
