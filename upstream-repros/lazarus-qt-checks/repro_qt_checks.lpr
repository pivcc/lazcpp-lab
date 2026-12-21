program repro_qt_checks;
{$mode objfpc}{$H+}
uses
  Interfaces, Forms, Controls, ComCtrls, StdCtrls, ExtCtrls, Classes, SysUtils;

type
  THandler = class
    Panel: TPanel;
    UseRelease: Boolean;
    procedure OnEdChange(Sender: TObject);
  end;

procedure THandler.OnEdChange(Sender: TObject);
var
  P: TPanel;
begin
  Writeln('OnEdChange fired, UseRelease=', UseRelease);
  Flush(Output);
  if Panel = nil then Exit;
  P := Panel;
  Panel := nil;
  if UseRelease then
    Application.ReleaseComponent(P)
  else
    P.Free;
end;

procedure RunLab12;
var
  F: TForm;
  LV: TListView;
  It: TListItem;
  I: Integer;
begin
  F := TForm.CreateNew(nil);
  F.SetBounds(40, 40, 560, 380);
  LV := TListView.Create(F);
  LV.Parent := F;
  LV.SetBounds(16, 16, 280, 160);
  LV.ViewStyle := vsReport;
  with LV.Columns.Add do begin Caption := 'Key'; Width := 120; end;
  with LV.Columns.Add do begin Caption := 'Val'; Width := 120; end;
  for I := 0 to 2 do
  begin
    It := LV.Items.Add;
    It.Caption := 'Row-' + IntToStr(I);
    It.SubItems.Add(Chr(Ord('A') + I));
  end;
  F.Show;
  Application.ProcessMessages;
  LV.ViewStyle := vsList;
  Application.ProcessMessages;
  LV.ViewStyle := vsIcon;
  Application.ProcessMessages;
  LV.ViewStyle := vsReport;
  Application.ProcessMessages;
  F.BorderStyle := bsDialog;
  Application.ProcessMessages;
  LV.ViewStyle := vsList;
  Application.ProcessMessages;
  LV.ViewStyle := vsIcon;
  Application.ProcessMessages;
  LV.ViewStyle := vsReport;
  Application.ProcessMessages;
  Writeln('LAB12_SURVIVED');
  F.Free;
end;

procedure RunLab27(UseRelease: Boolean);
var
  F: TForm;
  P: TPanel;
  Ed: TEdit;
  H: THandler;
begin
  F := TForm.CreateNew(nil);
  F.SetBounds(40, 40, 320, 200);
  P := TPanel.Create(F);
  P.Parent := F;
  Ed := TEdit.Create(P);
  Ed.Parent := P;
  H := THandler.Create;
  H.Panel := P;
  H.UseRelease := UseRelease;
  Ed.OnChange := @H.OnEdChange;
  F.Show;
  Application.ProcessMessages;
  Ed.Text := 'trigger-uaf';
  Application.ProcessMessages;
  if UseRelease then
    Writeln('LAB27_RELEASE_SURVIVED')
  else
    Writeln('LAB27_FREE_SURVIVED');
  H.Free;
  F.Free;
end;

var
  Mode: string;
begin
  Mode := '';
  if ParamCount >= 1 then Mode := ParamStr(1);
  Application.Initialize;
  if Mode = 'lab12' then
    RunLab12
  else if Mode = 'lab27_free' then
    RunLab27(False)
  else if Mode = 'lab27_release' then
    RunLab27(True)
  else
  begin
    Writeln('Usage: repro_qt_checks lab12|lab27_free|lab27_release');
    Halt(2);
  end;
end.
