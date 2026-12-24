program fuzz_lcl_image_criot;
{$mode objfpc}{$H+}
uses
  {$IFDEF USE_CMEM}cmem,{$ENDIF}
  SysUtils, Classes, FPImage, IntfGraphics;

var
  SeedBuf: array[0..4095] of Byte;
  CurIter: Integer;
  RngState: UInt64;

{$PUSH}{$Q-}{$R-}
function NextU64: UInt64;
begin
  RngState := RngState xor (RngState shl 13);
  RngState := RngState xor (RngState shr 7);
  RngState := RngState xor (RngState shl 17);
  Result := RngState;
end;
{$POP}

function NextInt(N: Integer): Integer;
begin
  if N <= 0 then Exit(0);
  Result := Integer(NextU64 mod UInt64(N));
end;

procedure PutBytes(var Len: Integer; const B: array of Byte);
var I: Integer;
begin
  Len := Length(B);
  for I := 0 to High(B) do SeedBuf[I] := B[I];
end;

procedure PutStr(var Len: Integer; const S: AnsiString);
var I: Integer;
begin
  Len := Length(S);
  for I := 1 to Length(S) do SeedBuf[I - 1] := Byte(S[I]);
end;

procedure MakeReader(Idx: Integer; out R: TFPCustomImageReader; out Name: string);
begin
  case Idx of
    0: begin R := TLazReaderXPM.Create; Name := 'LZ_XPM'; end;
    1: begin R := TLazReaderBMP.Create; Name := 'LZ_BMP'; end;
    2: begin R := TLazReaderPNG.Create; Name := 'LZ_PNG'; end;
    3: begin R := TLazReaderTiff.Create; Name := 'LZ_TIFF'; end;
    4: begin R := TLazReaderIcnsPart.Create; Name := 'LZ_ICNS'; end;
  else
    R := nil; Name := '?';
  end;
end;

procedure SeedForReader(Idx, Variant: Integer; out Len: Integer);
begin
  FillChar(SeedBuf, 256, 0);
  case Idx of
    // Valid minimal XPM seeds (different valid color encodings, zero PoCs)
    0: case Variant mod 3 of
         0: PutStr(Len, '/* XPM */'#10'static char *x[] = {'#10'"2 2 2 1",'#10'". c #000000",'#10'"# c #FFFFFF",'#10'".#",'#10'"#."};'#10);
         1: PutStr(Len, '/* XPM */'#10'static char *x[] = {'#10'"1 1 1 1",'#10'"a c red",'#10'"a"'#10'};'#10);
       else
         PutStr(Len, '/* XPM */'#10'"4 2 2 2",'#10'".. c none",'#10'"## c #00FF00",'#10'"..##..##",'#10'"##..##.."'#10);
       end;
    1: PutBytes(Len, [$42,$4D, $3A,0,0,0, 0,0,0,0, $36,0,0,0, $28,0,0,0, 4,0,0,0, 2,0,0,0, 1,0, 8,0, 1,0,0,0, 4,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0, 0,0,0,0]);
    2: PutBytes(Len, [$89,$50,$4E,$47,$0D,$0A,$1A,$0A, 0,0,0,13, $49,$48,$44,$52, 0,0,0,4, 0,0,0,2, 8,2,0,0,0, 0,0,0,0]);
    3: PutBytes(Len, [Ord('I'),Ord('I'),42,0, 8,0,0,0, 1,0, 0,1,4,0,1,0,0,0,4,0,0,0, 0,0,0,0]);
    4: PutStr(Len, 'icns'#0#0#0#16'is32'#0#0#0#8);
  else
    Len := 16;
  end;
end;

procedure MutateAsciiToken(var Len: Integer);
const
  DecVals: array[0..11] of AnsiString = (
    '0', '1', '2', '4', '255', '4096', '65535', '1048576',
    '16777216', '2147483647', '4294967295', '4294967296'
  );
var
  Starts, Ends: array[0..31] of Integer;
  Count, I, Pick, OldLen, NewLen, Delta: Integer;
  Tok: AnsiString;
begin
  Count := 0;
  I := 0;
  while (I < Len) and (Count < Length(Starts)) do
  begin
    if (SeedBuf[I] >= Ord('0')) and (SeedBuf[I] <= Ord('9')) then
    begin
      Starts[Count] := I;
      while (I < Len) and (SeedBuf[I] >= Ord('0')) and (SeedBuf[I] <= Ord('9')) do Inc(I);
      Ends[Count] := I;
      Inc(Count);
    end else
      Inc(I);
  end;
  if Count = 0 then Exit;
  Pick := NextInt(Count);
  Tok := DecVals[NextInt(Length(DecVals))];
  OldLen := Ends[Pick] - Starts[Pick];
  NewLen := Length(Tok);
  Delta := NewLen - OldLen;
  if Len + Delta > 512 then Exit;
  if Delta <> 0 then
    Move(SeedBuf[Ends[Pick]], SeedBuf[Ends[Pick] + Delta], Len - Ends[Pick]);
  for I := 1 to NewLen do
    SeedBuf[Starts[Pick] + I - 1] := Byte(Tok[I]);
  Len := Len + Delta;
end;

procedure MutateDuplicateLine(var Len: Integer);
var
  Starts, Ends: array[0..31] of Integer;
  Count, I, LineStart, Pick, LineLen, InsPos: Integer;
begin
  Count := 0;
  LineStart := 0;
  for I := 0 to Len - 1 do
  begin
    if SeedBuf[I] = 10 then
    begin
      if (I > LineStart) and (Count < Length(Starts)) then
      begin
        Starts[Count] := LineStart;
        Ends[Count] := I + 1;
        Inc(Count);
      end;
      LineStart := I + 1;
    end;
  end;
  if Count = 0 then Exit;
  Pick := NextInt(Count);
  LineLen := Ends[Pick] - Starts[Pick];
  if (LineLen <= 0) or (Len + LineLen > 512) then Exit;
  InsPos := Ends[Pick];
  Move(SeedBuf[InsPos], SeedBuf[InsPos + LineLen], Len - InsPos);
  Move(SeedBuf[Starts[Pick]], SeedBuf[InsPos], LineLen);
  Len := Len + LineLen;
end;

procedure Mutate(var Len: Integer);
const
  IntVals: array[0..14] of LongWord = (
    0, 1, 2, 4, 8, 16, 255, 256, 1024, 4096, 8192, 16384, 32767, 32768, 65535
  );
var Ops, K, Pos, V: Integer;
    U: LongWord;
begin
  Ops := 1 + NextInt(3);
  for K := 1 to Ops do
  begin
    case NextInt(10) of
      0: if Len > 0 then SeedBuf[NextInt(Len)] := Byte(NextInt(256));
      1: if Len > 4 then
         begin
           Pos := NextInt(Len);
           case NextInt(7) of
             0: V := 0; 1: V := 1; 2: V := 8; 3: V := $FF; 4: V := $7F; 5: V := $80; else V := $FE;
           end;
           SeedBuf[Pos] := Byte(V);
         end;
      2: if Len > 8 then
         begin
           Pos := NextInt(Len - 3);
           SeedBuf[Pos] := $FF; SeedBuf[Pos+1] := $FF; SeedBuf[Pos+2] := $FF; SeedBuf[Pos+3] := $FF;
         end;
      3: if Len < 512 then
         begin
           V := 1 + NextInt(16);
           while (V > 0) and (Len < 512) do
           begin
             SeedBuf[Len] := Byte(NextInt(256)); Inc(Len); Dec(V);
           end;
         end;
      4: if Len > 8 then Len := Len - 1 - NextInt(Len div 4 + 1);
      5: if Len > 4 then
         begin
           Pos := NextInt(Len - 1);
           SeedBuf[Pos] := Byte($FF); SeedBuf[Pos+1] := Byte($FF);
         end;
      6: if Len > 8 then
         begin
           Pos := NextInt(Len);
           SeedBuf[Pos] := Byte(1 + NextInt(64));
         end;
      7: if Len > 8 then
         begin
           U := IntVals[NextInt(Length(IntVals))];
           if NextInt(2) = 0 then
           begin
             Pos := NextInt(Len - 1);
             SeedBuf[Pos] := Byte(U and $FF);
             SeedBuf[Pos+1] := Byte((U shr 8) and $FF);
           end else
           begin
             Pos := NextInt(Len - 3);
             SeedBuf[Pos] := Byte(U and $FF);
             SeedBuf[Pos+1] := Byte((U shr 8) and $FF);
             SeedBuf[Pos+2] := Byte((U shr 16) and $FF);
             SeedBuf[Pos+3] := Byte((U shr 24) and $FF);
           end;
         end;
      8: MutateAsciiToken(Len);
      9: MutateDuplicateLine(Len);
    end;
  end;
  if Len < 0 then Len := 0;
  if Len > 512 then Len := 512;
end;

procedure SaveHit(const OutDir, Tag: string; Len: Integer);
var
  FS: TFileStream;
  SavePath: string;
begin
  SavePath := IncludeTrailingPathDelimiter(OutDir) + Tag + '_' + IntToStr(CurIter) + '.bin';
  FS := TFileStream.Create(SavePath, fmCreate);
  try
    if Len > 0 then FS.WriteBuffer(SeedBuf[0], Len);
  finally
    FS.Free;
  end;
end;

var
  TargetIdx, Iters, Len: Integer;
  R: TFPCustomImageReader;
  RName, OutDir, Sig: string;
  Img: TLazIntfImage;
  MS: TMemoryStream;
  ExcTotal, BugHits, SlowHits: Integer;
  T0, Dt: QWord;
  Seen: TStringList;
begin
  TargetIdx := StrToIntDef(ParamStr(1), 0);
  Iters := StrToIntDef(ParamStr(2), 1000);
  OutDir := ParamStr(3);
  if OutDir = '' then OutDir := '/home/pivlinux/hunt_lab/lcl_hits';
  ForceDirectories(OutDir);
  {$PUSH}{$Q-}{$R-}RngState := UInt64(StrToInt64Def(ParamStr(4), 1337)) * 2685821657736338717 + 1;{$POP}

  Seen := TStringList.Create;
  Seen.Sorted := True;
  Seen.Duplicates := dupIgnore;
  ExcTotal := 0; BugHits := 0; SlowHits := 0;
  MakeReader(TargetIdx, R, RName);
  if R = nil then Halt(2);
  try
    for CurIter := 1 to Iters do
    begin
      SeedForReader(TargetIdx, CurIter, Len);
      if CurIter > 3 then Mutate(Len);
      if (CurIter > 3) and (CurIter mod 3 = 0) then Mutate(Len);
      MS := TMemoryStream.Create;
      Img := TLazIntfImage.Create(0, 0);
      try
        if Len > 0 then MS.WriteBuffer(SeedBuf[0], Len);
        MS.Position := 0;
        T0 := GetTickCount64;
        try
          Img.LoadFromStream(MS, R);
          Dt := GetTickCount64 - T0;
          if Dt > 150 then
          begin
            Sig := RName + ':ORACLE_SLOW';
            if Seen.IndexOf(Sig) < 0 then
            begin
              Seen.Add(Sig);
              Inc(SlowHits);
              SaveHit(OutDir, RName + '_SLOW_' + IntToStr(Dt) + 'ms', Len);
              WriteLn(StdErr, '!!! ORACLE [', Sig, '] iter=', CurIter, ' len=', Len, ' ms=', Dt);
              Flush(StdErr);
            end;
          end;
        except
          on E: FPImageException do Inc(ExcTotal);
          on E: EReadError do Inc(ExcTotal);
          on E: EStreamError do Inc(ExcTotal);
          on E: EOutOfMemory do Inc(ExcTotal);
          on E: Exception do
          begin
            // Filter expected parse/syntax exceptions from TLazReaderXPM and TLazReaderTiff
            if (Pos('xpm stream', E.Message) > 0) or
               (Pos('Unexpected end of xpm', E.Message) > 0) or
               (Pos('Offset outside of stream', E.Message) > 0) or
               (Pos('EntryCount=', E.Message) > 0) or
               (Pos('expected single unsigned value', E.Message) > 0) or
               (Pos('Tags must be in ascending order', E.Message) > 0) then
              Inc(ExcTotal)
            else begin
              Sig := RName + ':' + E.ClassName + ':' + Copy(E.Message, 1, 80);
              if Seen.IndexOf(Sig) < 0 then
              begin
                Seen.Add(Sig);
                Inc(BugHits);
                SaveHit(OutDir, RName + '_' + E.ClassName, Len);
                WriteLn(StdErr, '!!! HIT [', Sig, '] iter=', CurIter, ' len=', Len);
                DumpExceptionBackTrace(StdErr);
                Flush(StdErr);
              end;
            end;
          end;
        end;
      finally
        Img.Free; MS.Free;
      end;
      if CurIter mod 500 = 0 then
      begin
        R.Free; MakeReader(TargetIdx, R, RName);
      end;
    end;
  finally
    R.Free; Seen.Free;
  end;
  WriteLn(StdErr, '[DONE] ', RName, ' iters=', Iters, ' expected_exc=', ExcTotal, ' bug_hits=', BugHits, ' slow_hits=', SlowHits);
end.
