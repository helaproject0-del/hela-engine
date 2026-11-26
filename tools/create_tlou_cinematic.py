#!/usr/bin/env python3
"""
HELA Engine: Rapid TLOU Cinematic Demo Creator
==============================================
Generates high-fidelity, dramatic, The Last of Us (TLOU)-style cinematic cutscenes
with handheld camera shake, 2.39:1 letterbox black bars, volumetric fog,
dialogue subtitles, atmospheric audio cues, and seamless gameplay handoff.

Usage:
  python tools/create_tlou_cinematic.py [--play]
"""

import sys
import os
import argparse
import subprocess
from pathlib import Path

ENGINE_ROOT = Path(__file__).resolve().parent.parent

def build_tlou_cinematic_sequence():
    seq_dir = ENGINE_ROOT / "assets" / "sequences"
    seq_dir.mkdir(parents=True, exist_ok=True)
    seq_path = seq_dir / "tlou_cinematic_demo.hela_seq"

    # 3-Act Cinematic Architecture:
    # Shot 1: Establishing Crane Descent (Ruined Quarantine Zone with drifting fog)
    # Shot 2: Tactical Low Dolly Push (Bravo Sniper & Patrol Bot watching the gate)
    # Shot 3: Over-The-Shoulder Tension Push (Behind Player with handheld shake -> Handoff to Gameplay)
    seq_content = """[SEQUENCE]
Version=2.0
Name=TLOU_Cinematic_Demo
ShotCount=3
ActorTrackCount=1
CueCount=5
Skippable=1
HidePlayer=0
PlaybackMode=1
OnCompleteEvent=tlou_gameplay_start

[SHOT]
Chapter=PROLOGUE // QUARANTINE ZONE
Title=ASHES OF SURVIVAL
Subtitle=Twenty years after the collapse, nature claims the concrete checkpoints.
TechBadge=VOLUMETRIC OVERCAST // 2.39:1 ANAMORPHIC // PBR WETNESS
Duration=5.5
StartPos=0.0, 7.5, 24.0
EndPos=0.0, 3.2, 16.0
StartYaw=-90.0
EndYaw=-90.0
StartPitch=-16.0
EndPitch=-8.0
StartTimeOfDay=16.8
EndTimeOfDay=16.95
FogDensity=0.18
StartFov=60.0
EndFov=46.0
CameraShake=0.05
FadeInDuration=1.2
FadeOutDuration=0.3
LetterboxRatio=0.125
Easing=1
LookAtTarget=Player_Shooter_Operative
FadeColor=0.0, 0.0, 0.0

[SHOT]
Chapter=CHAPTER I // PERIMETER PATROL
Title=EYES IN THE MIST
Subtitle=Bravo sniper and delta scout hold the perimeter against hostile squads.
TechBadge=HANDHELD DOLLY // DYNAMIC SHADOWS // LISTEN MODE
Duration=5.0
StartPos=-6.5, 2.0, 10.0
EndPos=-3.2, 1.8, 2.0
StartYaw=-65.0
EndYaw=-85.0
StartPitch=-4.0
EndPitch=-2.0
StartTimeOfDay=16.95
EndTimeOfDay=17.1
FogDensity=0.20
StartFov=45.0
EndFov=52.0
CameraShake=0.09
FadeInDuration=0.2
FadeOutDuration=0.4
LetterboxRatio=0.125
Easing=2
LookAtTarget=Bravo_Overwatch_Sniper
FadeColor=0.0, 0.0, 0.0

[SHOT]
Chapter=CHAPTER II // CONTACT IMMINENT
Title=INTO THE BREACH
Subtitle=Check weapons. Keep low. Engage targets on your call.
TechBadge=SEAMLESS GAMEPLAY HANDOFF // TWO-BONE FOREGRIP IK
Duration=4.8
StartPos=0.0, 2.8, 14.5
EndPos=0.0, 1.85, 12.8
StartYaw=-90.0
EndYaw=-90.0
StartPitch=-6.0
EndPitch=-3.0
StartTimeOfDay=17.1
EndTimeOfDay=17.2
FogDensity=0.17
StartFov=52.0
EndFov=58.0
CameraShake=0.11
FadeInDuration=0.2
FadeOutDuration=0.8
LetterboxRatio=0.125
Easing=1
LookAtTarget=Player_Shooter_Operative
FadeColor=0.0, 0.0, 0.0

[ACTOR_TRACK]
EntityName=Delta_Assault_Leader
AnimClip=
StartTime=0.0
EndTime=15.0
StartPos=5.0, 0.0, 0.0
EndPos=3.5, 0.0, -1.5
StartYaw=180.0
EndYaw=200.0
AnimatePosition=1
AnimateRotation=1
LoopAnim=1

[CUE]
Time=0.3
Type=1
Key=assets/audio/freesound/dungeon_wind_drone.wav
Text=
Param=0.85

[CUE]
Time=1.0
Type=6
Key=DISPATCH
Text=All units, report. Heavy fog rolling in from Sector 4. Keep your comms clear.
Param=4.0

[CUE]
Time=5.8
Type=6
Key=BRAVO SNIPER
Text=Movement on the ridge... hostiles sighted near the barricades. Holding fire.
Param=3.8

[CUE]
Time=9.5
Type=1
Key=assets/audio/freesound/combat_magazine_reload.wav
Text=
Param=0.9

[CUE]
Time=10.2
Type=6
Key=OPERATIVE
Text=Weapons hot. Watch your corners and take them down.
Param=3.5
"""

    seq_path.write_text(seq_content, encoding="utf-8")
    print(f"[OK] Generated TLOU Cinematic Sequence: {seq_path.relative_to(ENGINE_ROOT)}")
    return seq_path

def launch_cinematic_demo():
    build_tlou_cinematic_sequence()
    exe = ENGINE_ROOT / "HelaEngine.exe"
    if not exe.exists():
        print("[ERROR] HelaEngine.exe not found! Compile engine first.")
        return

    cmd = [
        str(exe),
        "--vulkan",
        "--play",
        "--scene", "assets/scenes/tactical_shooter_sandbox.hela"
    ]
    print(f"\n[LAUNCH] Starting HELA Cinematic Experience...")
    print(f"Command: {' '.join(cmd)}\n")
    subprocess.Popen(cmd, cwd=str(ENGINE_ROOT))

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="HELA TLOU Cinematic Demo Creator")
    parser.add_argument("--play", action="store_true", help="Launch live demo in engine immediately")
    args = parser.parse_args()

    if args.play:
        launch_cinematic_demo()
    else:
        build_tlou_cinematic_sequence()
        print("\nRun with '--play' or execute:")
        print("  python tools/create_tlou_cinematic.py --play\n")
