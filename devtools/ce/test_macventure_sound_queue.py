#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the production sound queue drain with a recording mixer/event pump.

This checks queue ordering and cancellation, not audio decoding or interpreter
equivalence. Supply a disposable output directory; no game assets are needed.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    repo = Path(__file__).resolve().parents[2]
    source = repo / 'engines/macventure/macventure.cpp'
    text = source.read_text()
    function = text[text.index('void MacVentureEngine::playSounds(bool) {'):]
    function = function[:function.index('\n}\n') + 3]
    support = r'''
#include <vector>
#include <cassert>
#include <cstdint>
using uint32=uint32_t;using uint=unsigned;
#include <stdexcept>
#include <cstdio>
enum {kSoundPlay=1, kSoundPlayAndWait=2, kSoundStop=3, kGameStateQuitting=9};
struct QueuedSound {int id, reference;};
struct Queue:std::vector<QueuedSound> {using std::vector<QueuedSound>::operator=;void remove_at(int n){erase(begin()+n);}};
struct Mixer {
    int now=0, end=0;
    std::vector<int> starts, times;
    int stops=0;
    void stop(){end=now;++stops;}
    void playSound(int id){starts.push_back(id);times.push_back(now);end=now+id;}
    bool playing(){return now<end;}
};
struct System {Mixer *m;void delayMillis(int n){m->now+=n;}};
System *g_system;
struct Gui {int cancellations=0;void cancelInteraction(){++cancellations;}};
struct MacVentureEngine {
    Gui gui; Gui *_gui=&gui;
    Queue _soundQueue;
    Mixer mixer;
    Mixer *_soundManager=&mixer;
    int _gameState=0, events=0, draws=0, quitAt=0, resetAt=0, profile=0, rngCalls=0, rngResult=0;
    uint32 _soundQueueGeneration=0;
    bool isAmiga(){return profile!=0;}bool isDejaVu(){return profile==1;}bool isDejaVu2(){return profile==2;}bool isShadowgate(){return profile==3;}bool isUninvited(){return profile==4;}
    unsigned randomForScript(unsigned bound){assert(bound==3);++rngCalls;return rngResult;}
    bool _waitingForSound=false;
    bool isSoundPlaying(){return mixer.playing();}
    void processEvents(){++events;if(quitAt && mixer.now>=quitAt)_gameState=kGameStateQuitting;if(resetAt && mixer.now>=resetAt){++_soundQueueGeneration;_soundQueue.clear();mixer.stop();_waitingForSound=false;}}
    void refreshScreen(){++draws;}
    void playSounds(bool);
    void observeSoundSubmission(const QueuedSound&){}
};
void require(bool result){if(!result)throw std::runtime_error("sound queue assertion");}
'''
    cases = r'''
int main(){try {
    int count=0;
    {
        MacVentureEngine e;System s{&e.mixer};g_system=&s;
        e._soundQueue={{2,20},{2,35}};e.playSounds(true);
        require(e.mixer.starts==std::vector<int>({20,35}));
        require(e.mixer.times==std::vector<int>({0,20}) && e.mixer.now==55);
        require(e.events>0 && e.draws==e.events && !e._waitingForSound && e.gui.cancellations==2);++count;
    }
    {
        MacVentureEngine e;System s{&e.mixer};g_system=&s;
        e._soundQueue={{1,100},{3,0}};e.playSounds(true);
        require(!e.mixer.playing() && e.mixer.now==0 && e.mixer.stops==1);++count;
    }
    {
        MacVentureEngine e;System s{&e.mixer};g_system=&s;
        e._soundQueue={{2,0}};e.playSounds(true);e.playSounds(true);
        require(e.mixer.now==0 && !e.events && e._soundQueue.empty());++count;
    }
    {
        MacVentureEngine e;System s{&e.mixer};g_system=&s;e.quitAt=10;
        e._soundQueue={{2,100},{2,200}};e.playSounds(true);
        require(e.mixer.starts.size()==1 && e.mixer.now<=15);
        require(e._soundQueue.empty() && !e.mixer.playing() && !e._waitingForSound);++count;
    }
    {
        MacVentureEngine e;System s{&e.mixer};g_system=&s;
        e._soundQueue={{2,25},{1,100}};e.playSounds(false);
        require(e.mixer.times==std::vector<int>({0,25}) && e.mixer.playing());++count;
    }
    {
        MacVentureEngine e;System s{&e.mixer};g_system=&s;
        e._soundQueue={{1,100},{1,200}};e.playSounds(true);
        require(e.mixer.times==std::vector<int>({0,0}) && e.mixer.end==200);++count;
    }
    for(int profile=2;profile<=4;++profile){
        for(int first:{kSoundPlay,kSoundPlayAndWait})for(int second:{kSoundPlay,kSoundPlayAndWait}){
            MacVentureEngine e;System s{&e.mixer};g_system=&s;e.profile=profile;
            e._soundQueue={{first,20},{second,35}};e.playSounds(true);
            require(e.mixer.times==std::vector<int>({0,20}));
            require(e.mixer.now==(second==kSoundPlay?20:55)&&e.mixer.playing()==(second==kSoundPlay));++count;
        }
        for(bool reset:{false,true}){
            MacVentureEngine e;System s{&e.mixer};g_system=&s;e.profile=profile;e.mixer.end=100;
            if(reset)e.resetAt=10;else e.quitAt=10;
            e._soundQueue={{kSoundPlay,20}};e.playSounds(true);
            require(e.mixer.starts.empty()&&e._soundQueue.empty()&&!e.mixer.playing()&&!e._waitingForSound);++count;
        }
        MacVentureEngine e;System s{&e.mixer};g_system=&s;e.profile=profile;
        e._soundQueue={{kSoundPlay,100},{kSoundStop,0}};e.playSounds(true);
        require(e.mixer.now==0&&!e.mixer.playing());++count;
    }
    {
        MacVentureEngine e;System s{&e.mixer};g_system=&s;e.profile=1;
        e._soundQueue={{kSoundPlay,5},{kSoundPlay,7}};e.playSounds(true);
        require(e.mixer.times==std::vector<int>({0,5})&&e.mixer.now==15&&!e.mixer.playing());++count;
    }
    for(int profile=1;profile<=4;++profile){
        MacVentureEngine e;System s{&e.mixer};g_system=&s;e.profile=profile;
        int cue=profile==1?2:profile==2?4:profile==3?15:11;e._soundQueue={{kSoundPlay,cue}};e.playSounds(true);
        require(e.mixer.now>=cue&&!e.mixer.playing());++count;
    }
    for(int result=0;result<=2;++result)for(int cue:{3,14})for(int tag:{kSoundPlay,kSoundPlayAndWait}){
        MacVentureEngine e;System s{&e.mixer};g_system=&s;e.profile=4;e.rngResult=result;
        e._soundQueue={{tag,cue}};e.playSounds(true);int repetitions=3+result;
        require(e.rngCalls==1&&e.mixer.starts==std::vector<int>(repetitions,cue));
        int interval=(cue+4)/5*5;
        for(int i=0;i<repetitions;++i)require(e.mixer.times[i]==i*interval);
        require(e.mixer.now==(repetitions-(tag==kSoundPlay?1:0))*interval);
        require(e.mixer.playing()==(tag==kSoundPlay));++count;
    }
    for(int profile=0;profile<=3;++profile)for(int cue:{3,14}){
        MacVentureEngine e;System s{&e.mixer};g_system=&s;e.profile=profile;e._soundQueue={{kSoundPlay,cue}};e.playSounds(true);
        require(e.rngCalls==0&&e.mixer.starts.size()==1);++count;
    }
    for(bool reset:{false,true}){
        MacVentureEngine e;System s{&e.mixer};g_system=&s;e.profile=4;e.rngResult=2;
        if(reset)e.resetAt=5;else e.quitAt=5;
        e._soundQueue={{kSoundPlay,3}};e.playSounds(true);
        require(e.rngCalls==1&&e.mixer.starts.size()==1&&!e.mixer.playing()&&e._soundQueue.empty());++count;
    }
    printf("PASS %d sound queue contracts\n",count);
}catch(const std::exception &e){fprintf(stderr,"%s\n",e.what());return 1;}}
'''
    (out / 'probe.cpp').write_text(support + function + cases)
    (out / 'CMakeLists.txt').write_text(
        'cmake_minimum_required(VERSION 3.16)\n'
        'project(macventure_sound_queue LANGUAGES CXX)\n'
        'add_executable(probe probe.cpp)\n')
    cmake = (r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools'
             r'\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe')
    subprocess.run([cmake, '-S', str(out), '-B', str(out / 'build'),
                    '-G', 'Visual Studio 17 2022', '-A', 'x64'], check=True)
    subprocess.run([cmake, '--build', str(out / 'build'), '--config', 'Release'], check=True)
    run = subprocess.run([str(out / 'build/Release/probe.exe')],
                         capture_output=True, text=True, timeout=10, check=True)
    receipt = {'result': 'PASS', 'contracts': int(run.stdout.split()[1]),
               'scope': 'compiled production queue drain with recording dependencies',
               'source_sha256': hashlib.sha256(source.read_bytes()).hexdigest(),
               'output': run.stdout.strip()}
    (out / 'receipt.json').write_text(json.dumps(receipt, indent=2))
    print(json.dumps(receipt))


if __name__ == '__main__':
    main()
