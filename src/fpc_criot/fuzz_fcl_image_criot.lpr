program fuzz_fcl_image_criot;
{$mode objfpc}{$H+}
uses
  SysUtils, Classes, FPImage,
  FPReadBMP, FPReadDDS, FPReadGIF, FPReadHDR, FPReadICO,
  FPReadJPEG, FPReadPCX, FPReadPNG, FPReadPNM, FPReadPSD, FPReadQOI,
  FPReadTGA, FPReadTIFF, FPReadWebP, FPReadXPM, FPReadXWD;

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

procedure MakeReader(Idx: Integer; out R: TFPCustomImageReader; out Name: string);
begin
  case Idx of
    0:  begin R := TFPReaderBMP.Create;   Name := 'BMP';  end;
    1:  begin R := TFPReaderDDS.Create;   Name := 'DDS';  end;
    2:  begin R := TFPReaderGIF.Create;   Name := 'GIF';  end;
    3:  begin R := TFPReaderHDR.Create;   Name := 'HDR';  end;
    5:  begin R := TFPReaderICO.Create;   Name := 'ICO';  end;
    6:  begin R := TFPReaderJPEG.Create;  Name := 'JPEG'; end;
    7:  begin R := TFPReaderPCX.Create;   Name := 'PCX';  end;
    8:  begin R := TFPReaderPNG.Create;   Name := 'PNG';  end;
    9:  begin R := TFPReaderPNM.Create;   Name := 'PNM';  end;
    10: begin R := TFPReaderPSD.Create;   Name := 'PSD';  end;
    11: begin R := TFPReaderQOI.Create;   Name := 'QOI';  end;
    12: begin R := TFPReaderTarga.Create; Name := 'TGA';  end;
    13: begin R := TFPReaderTIFF.Create;  Name := 'TIFF'; end;
    14: begin R := TFPReaderWebP.Create;  Name := 'WEBP'; end;
    15: begin R := TFPReaderXPM.Create;   Name := 'XPM';  end;
    16: begin R := TFPReaderXWD.Create;   Name := 'XWD';  end;
  else
    R := nil; Name := '?';
  end;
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

procedure SeedForReader(Idx: Integer; out Len: Integer);
begin
  FillChar(SeedBuf, 256, 0);
  case Idx of
    0:  PutBytes(Len, [$42,$4D, $3A,0,0,0, 0,0,0,0, $36,0,0,0, $28,0,0,0, 4,0,0,0, 2,0,0,0, 1,0, 8,0, 1,0,0,0, 4,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0, 0,0,0,0]);
    1:  PutBytes(Len, [$44,$44,$53,$20, $7C,0,0,0, 7,0,0,0, 2,0,0,0, 4,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0]);
    2:  PutStr(Len, 'GIF89a'#4#0#2#0#$80#0#0#0#0#0#$FF#$FF#$FF#$2C#0#0#0#0#4#0#2#0#0#2#2#$44#1#$3B);
    3:  PutStr(Len, '#?RADIANCE'#10'FORMAT=32-bit_rle_rgbe'#10#10'-Y 2 +X 4'#10#0#0#0#0#0#0#0#0);
    5:  PutBytes(Len, [0,0, 1,0, 1,0, 4,4,0,0, 1,0, 32,0, 40,0,0,0, 22,0,0,0, $28,0,0,0, 4,0,0,0, 8,0,0,0, 1,0, 32,0, 0,0,0,0, 0,0,0,0]);
    6:  PutBytes(Len, [$FF,$D8,$FF,$E0, 0,16, $4A,$46,$49,$46,0, 1,1,0, 0,1,0,1,0,0, $FF,$C0, 0,11, 8,0,2,0,4, 1,1,$11,0, $FF,$DA, 0,8, 1,1,0, 0,63,0, 0,$FF,$D9]);
    7:  PutBytes(Len, [$0A, 5, 1, 8, 0,0,0,0, 3,0,1,0, 72,0,72,0]);
    8:  PutBytes(Len, [$89,$50,$4E,$47,$0D,$0A,$1A,$0A, 0,0,0,13, $49,$48,$44,$52, 0,0,0,4, 0,0,0,2, 8,2,0,0,0, 0,0,0,0]);
    9:  PutStr(Len, 'P6'#10'4 2'#10'255'#10'012345678901234567890123');
    10: PutStr(Len, '8BPS'#0#1#0#0#0#0#0#0#0#3#0#0#0#2#0#0#0#4#0#8#0#3#0#0#0#0#0#0#0#0#0#0#0#0#0#0);
    11: PutStr(Len, 'qoif'#0#0#0#4#0#0#0#2#4#0#0#0#0#0#0#0#0#1);
    12: PutBytes(Len, [0,0,2, 0,0,0,0,0, 0,0,0,0, 4,0, 2,0, 24,0, 0,0,0,0,0,0,0,0]);
    13: PutStr(Len, 'II*'#0#8#0#0#0#4#0#$00#1#4#0#1#0#0#0#4#0#0#0#$01#1#4#0#1#0#0#0#2#0#0#0#$02#1#3#0#1#0#0#0#8#0#0#0#$06#1#3#0#1#0#0#0#2#0#0#0#0#0#0#0);
    14: PutStr(Len, 'RIFF'#20#0#0#0'WEBPVP8L'#8#0#0#0#$2F#3#0#0#4#0#0#0);
    15: PutStr(Len, '/* XPM */'#10'static char *x[]={'#10'"4 2 1 1",'#10'". c #000000",'#10'"....",'#10'"...."};');
    16: PutBytes(Len, [0,0,0,108, 0,0,0,7, 0,0,0,2, 0,0,0,24, 0,0,0,4, 0,0,0,2, 0,0,0,0, 0,0,0,0, 0,0,0,24, 0,0,0,24, 0,0,0,0, 0,0,0,16]);
  else
    Len := 16;
  end;
  if Idx = 7 then Len := 128;
  if Idx = 16 then Len := 128;
end;

procedure Mutate(var Len: Integer);
var Ops, K, Pos, V: Integer;
begin
  Ops := 1 + NextInt(5);
  for K := 1 to Ops do
  begin
    case NextInt(6) of
      0: if Len > 0 then SeedBuf[NextInt(Len)] := Byte(NextInt(256));
      1: if Len > 4 then
         begin
           Pos := NextInt(Len);
           case NextInt(6) of
             0: V := 0; 1: V := 1; 2: V := $FF; 3: V := $7F; 4: V := $80; else V := $FE;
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
    end;
  end;
  if Len < 0 then Len := 0;
  if Len > 512 then Len := 512;
end;

var
  TargetIdx, Iters, Len: Integer;
  R: TFPCustomImageReader;
  RName, OutDir, Sig, SavePath: string;
  Img: TFPMemoryImage;
  MS: TMemoryStream;
  FS: TFileStream;
  ExcTotal, BugHits: Integer;
  Seen: TStringList;
begin
  TargetIdx := StrToIntDef(ParamStr(1), -1);
  Iters := StrToIntDef(ParamStr(2), 5000);
  OutDir := ParamStr(3);
  if OutDir = '' then OutDir := '/home/pivlinux/hunt_lab/hits';
  ForceDirectories(OutDir);
  {$PUSH}{$Q-}{$R-}RngState := UInt64(StrToInt64Def(ParamStr(4), 1337)) * 2685821657736338717 + 1;{$POP}

  Seen := TStringList.Create;
  Seen.Sorted := True;
  Seen.Duplicates := dupIgnore;
  ExcTotal := 0; BugHits := 0;
  MakeReader(TargetIdx, R, RName);
  if R = nil then Halt(2);
  try
    for CurIter := 1 to Iters do
    begin
      SeedForReader(TargetIdx, Len);
      if CurIter > 1 then Mutate(Len);
      if CurIter mod 3 = 0 then Mutate(Len);
      MS := TMemoryStream.Create;
      Img := TFPMemoryImage.Create(0, 0);
      try
        if Len > 0 then MS.WriteBuffer(SeedBuf[0], Len);
        MS.Position := 0;
        try
          Img.LoadFromStream(MS, R);
        except
          on E: FPImageException do Inc(ExcTotal);
          on E: EReadError do Inc(ExcTotal);
          on E: EStreamError do Inc(ExcTotal);
          on E: Exception do
          begin
            Sig := RName + ':' + E.ClassName + ':' + Copy(E.Message, 1, 80);
            if Seen.IndexOf(Sig) < 0 then
            begin
              Seen.Add(Sig);
              Inc(BugHits);
              SavePath := IncludeTrailingPathDelimiter(OutDir) + RName + '_' + E.ClassName + '_' + IntToStr(CurIter) + '.bin';
              FS := TFileStream.Create(SavePath, fmCreate);
              try if Len > 0 then FS.WriteBuffer(SeedBuf[0], Len); finally FS.Free; end;
              WriteLn(StdErr, '!!! HIT [', Sig, '] iter=', CurIter, ' len=', Len, ' saved=', SavePath);
              DumpExceptionBackTrace(StdErr);
              Flush(StdErr);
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
  WriteLn(StdErr, '[DONE] ', RName, ' iters=', Iters, ' expected_exc=', ExcTotal, ' bug_hits=', BugHits);
end.
