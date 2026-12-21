program verify42819;

{$mode objfpc}{$H+}
{$modeswitch objectivec1}

uses
  Interfaces, Forms, Controls, StdCtrls, SysUtils, Classes, CocoaAll;

procedure RunCase(const Mode: string);
var
  F: TForm;
  ScrollBox, ScrollBox2: TScrollBox;
  Dummy: TButton;
  Style: NSInteger;
begin
  Application.Initialize;
  Application.CaptureExceptions := False;
  Style := NSScroller.preferredScrollerStyle;
  WriteLn('CASE=', Mode, ' preferredScrollerStyle=', Style,
          ' (0=Legacy, 1=Overlay)');
  Flush(Output);

  F := TForm.CreateNew(nil);
  F.SetBounds(60, 60, 320, 240);
  ScrollBox := TScrollBox.Create(F);
  ScrollBox.Parent := F;
  ScrollBox.Align := alClient;
  F.Show;
  Application.ProcessMessages;

  if Mode = 'A_free' then
  begin
    ScrollBox.HorzScrollBar.Range := 800;
    ScrollBox.Free;
    Application.ProcessMessages;
  end
  else if Mode = 'B_release_idle' then
  begin
    ScrollBox.HorzScrollBar.Range := 800;
    Application.ReleaseComponent(ScrollBox);
    Application.Idle(False);
  end
  else if Mode = 'C_release_fifo' then
  begin
    Dummy := TButton.Create(F);
    Dummy.Parent := F;
    // IsFirstItem=True -> queues @FreeComponent before @doAdjustSize
    Application.ReleaseComponent(Dummy);
    // queues @doAdjustSize after @FreeComponent
    ScrollBox.HorzScrollBar.Range := 800;
    // IsFirstItem=False -> joins the same FComponentsToRelease batch
    Application.ReleaseComponent(ScrollBox);
    Application.ProcessMessages;
  end
  else if Mode = 'D_release_only' then
  begin
    ScrollBox.HorzScrollBar.Range := 800;
    Application.ReleaseComponent(ScrollBox);
    Application.ProcessMessages;
  end
  else if Mode = 'E_switch_free_first' then
  begin
    ScrollBox2 := TScrollBox.Create(F);
    ScrollBox2.Parent := F;
    ScrollBox2.SetBounds(0, 0, 160, 120);
    ScrollBox.HorzScrollBar.Range := 800;
    ScrollBox2.HorzScrollBar.Range := 800;
    ScrollBox.Free;
    Application.ProcessMessages;
  end
  else if Mode = 'F_switch_free_second' then
  begin
    ScrollBox2 := TScrollBox.Create(F);
    ScrollBox2.Parent := F;
    ScrollBox2.SetBounds(0, 0, 160, 120);
    ScrollBox.HorzScrollBar.Range := 800;
    ScrollBox2.HorzScrollBar.Range := 800;
    ScrollBox2.Free;
    Application.ProcessMessages;
  end
  else if Mode = 'G_free_form' then
  begin
    ScrollBox.HorzScrollBar.Range := 800;
    F.Free;
    Application.ProcessMessages;
  end
  else if Mode = 'H_live_adjust' then
  begin
    ScrollBox.HorzScrollBar.Range := 800;
    Application.ProcessMessages;
    ScrollBox.VertScrollBar.Range := 900;
    Application.ProcessMessages;
  end
  else
  begin
    WriteLn('Unknown mode: ', Mode);
    Halt(2);
  end;

  WriteLn('RESULT=', Mode, ' SURVIVED');
  Flush(Output);
end;

var
  Mode: string;
begin
  if ParamCount >= 1 then
    Mode := ParamStr(1)
  else
    Mode := 'A_free';
  RunCase(Mode);
end.
