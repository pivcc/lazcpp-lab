program oracle_runner;
{$mode objfpc}{$H+}

{ Generic pure-Pascal LCL oracle harness.
  Compile with: -gh -Criot -gl -Sa
  Exercises image loading + bitmap/pixel realization and .lfm / TPF0 stream
  deserialization across a caller-supplied directory or single file.
  Prints stable KEY=VALUE lines suitable for diff-oracle.py. }

uses
  {$IFDEF UNIX}cthreads,{$ENDIF}
  Classes, SysUtils, Interfaces, Forms, Controls, StdCtrls, ExtCtrls, ComCtrls,
  Grids, Menus, Graphics, LResources;

const
  MAX_PIXELS_TOUCH = 4096;

function Fnv1aByte(H: UInt32; B: Byte): UInt32; inline;
begin
  {$PUSH}{$R-}{$Q-}
  Result := (H xor B) * UInt32(16777619);
  {$POP}
end;

function SampleBitmapHash(Bmp: TBitmap): UInt32;
var
  Y, X, StepX, StepY: LongInt;
  C: TColor;
begin
  Result := UInt32(2166136261);
  if (Bmp = nil) or (Bmp.Width <= 0) or (Bmp.Height <= 0) then Exit;
  if (Bmp.Width > MAX_PIXELS_TOUCH) or (Bmp.Height > MAX_PIXELS_TOUCH) then Exit;
  StepX := Bmp.Width div 8;
  if StepX < 1 then StepX := 1;
  StepY := Bmp.Height div 8;
  if StepY < 1 then StepY := 1;
  Y := 0;
  while Y < Bmp.Height do
  begin
    X := 0;
    while X < Bmp.Width do
    begin
      C := Bmp.Canvas.Pixels[X, Y];
      Result := Fnv1aByte(Result, Byte(C and $FF));
      Result := Fnv1aByte(Result, Byte((C shr 8) and $FF));
      Result := Fnv1aByte(Result, Byte((C shr 16) and $FF));
      Inc(X, StepX);
    end;
    Inc(Y, StepY);
  end;
end;

procedure RunImageCase(const Path: string);
var
  Pic: TPicture;
  Bmp: TBitmap;
  W, H: LongInt;
  HashVal: UInt32;
begin
  Pic := TPicture.Create;
  try
    try
      Pic.LoadFromFile(Path);
      W := Pic.Width;
      H := Pic.Height;
      HashVal := 0;
      if (W > 0) and (H > 0) and (W <= MAX_PIXELS_TOUCH) and (H <= MAX_PIXELS_TOUCH) then
      begin
        Bmp := Pic.Bitmap;
        HashVal := SampleBitmapHash(Bmp);
      end;
      WriteLn('case=', ExtractFileName(Path), ' mode=image rc=0 w=', W, ' h=', H, ' hash=', IntToHex(HashVal, 8));
    except
      on E: Exception do
      begin
        WriteLn('case=', ExtractFileName(Path), ' mode=image rc=1 w=0 h=0 err=', E.ClassName);
      end;
    end;
  finally
    Pic.Free;
  end;
end;

procedure RunLfmCase(const Path: string);
var
  FS: TFileStream;
  Bin: TMemoryStream;
  Sig: array[0..3] of AnsiChar;
  Form: TForm;
  Rdr: TReader;
  N: LongInt;
  ChildCount: LongInt;
begin
  FS := nil;
  Bin := nil;
  Form := nil;
  try
    try
      FS := TFileStream.Create(Path, fmOpenRead or fmShareDenyWrite);
      Bin := TMemoryStream.Create;
      Form := TForm.CreateNew(nil);
      FillChar(Sig, SizeOf(Sig), 0);
      N := FS.Read(Sig, SizeOf(Sig));
      FS.Position := 0;
      if (N = 4) and (Sig = 'TPF0') then
        Bin.CopyFrom(FS, FS.Size)
      else
        LRSObjectTextToBinary(FS, Bin);

      Bin.Position := 0;
      Rdr := TReader.Create(Bin, 4096);
      try
        Rdr.ReadRootComponent(Form);
      finally
        Rdr.Free;
      end;
      ChildCount := Form.ComponentCount;
      WriteLn('case=', ExtractFileName(Path), ' mode=lfm rc=0 components=', ChildCount);
    except
      on E: Exception do
      begin
        WriteLn('case=', ExtractFileName(Path), ' mode=lfm rc=1 err=', E.ClassName);
      end;
    end;
  finally
    Form.Free;
    Bin.Free;
    FS.Free;
  end;
end;

procedure RunTarget(const Mode, Path: string);
var
  SR: TSearchRec;
  Files: TStringList;
  I: LongInt;
begin
  if DirectoryExists(Path) then
  begin
    Files := TStringList.Create;
    try
      if FindFirst(IncludeTrailingPathDelimiter(Path) + '*', faAnyFile, SR) = 0 then
      try
        repeat
          if (SR.Attr and faDirectory) <> 0 then Continue;
          Files.Add(IncludeTrailingPathDelimiter(Path) + SR.Name);
        until FindNext(SR) <> 0;
      finally
        FindClose(SR);
      end;
      Files.Sort;
      I := 0;
      while I < Files.Count do
      begin
        if Mode = 'image' then RunImageCase(Files[I])
        else RunLfmCase(Files[I]);
        Inc(I);
      end;
    finally
      Files.Free;
    end;
  end
  else if FileExists(Path) then
  begin
    if Mode = 'image' then RunImageCase(Path)
    else RunLfmCase(Path);
  end
  else
  begin
    WriteLn(StdErr, 'oracle_runner: path not found: ', Path);
    Halt(2);
  end;
end;

var
  Mode, TargetPath: string;
begin
  if ParamCount < 2 then
  begin
    WriteLn(StdErr, 'usage: oracle_runner <image|lfm> <file_or_dir>');
    Halt(2);
  end;
  Mode := LowerCase(ParamStr(1));
  TargetPath := ParamStr(2);
  if (Mode <> 'image') and (Mode <> 'lfm') then
  begin
    WriteLn(StdErr, 'oracle_runner: mode must be image or lfm');
    Halt(2);
  end;

  RegisterClasses([TForm, TButton, TLabel, TEdit, TMemo, TPanel, TImage,
                   TCheckBox, TRadioButton, TListBox, TComboBox, TScrollBox,
                   TProgressBar, TTrackBar, TStatusBar, TGroupBox, TImageList,
                   TStringGrid, TTreeView, TListView, TPageControl, TTabSheet,
                   TToolBar, TToolButton, TMainMenu, TMenuItem]);
  Application.Initialize;
  RunTarget(Mode, TargetPath);
end.
