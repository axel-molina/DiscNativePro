#include "YouTubeEmbedHtml.h"

juce::String buildYouTubeEmbedHtml(const juce::String& videoId, bool autoplay,
                                  const juce::String& originHost, int generation)
{
    juce::String html;
    html << "<!DOCTYPE html><html><head>"
         << "<meta charset='utf-8'>"
         << "<meta name='viewport' content='width=device-width, initial-scale=1'>"
         << "<meta name='referrer' content='strict-origin-when-cross-origin'>"
         << "<style>"
         << "*{margin:0;padding:0;box-sizing:border-box}"
         << "html,body{width:100%;height:100%;overflow:hidden;background:#000}"
         << "#player{width:100%;height:100%;position:absolute;top:0;left:0;border:none}"
         << "#blocker{position:absolute;top:0;left:0;width:100%;height:100%;z-index:10;background:transparent}"
         << "</style></head><body>";

    juce::String iframeSrc = "https://www.youtube.com/embed/" + videoId
                           + "?autoplay=" + (autoplay ? "1" : "0")
                           + "&controls=0&disablekb=1&fs=0&rel=0&enablejsapi=1";

    if (originHost.isNotEmpty())
        iframeSrc += "&origin=" + originHost;

    html << "<iframe id='player' src='" << iframeSrc << "' "
         << "referrerpolicy='strict-origin-when-cross-origin' "
         << "allow='accelerometer; autoplay; clipboard-write; encrypted-media; gyroscope; picture-in-picture' "
         << "allowfullscreen></iframe>"
         << "<div id='blocker'></div>"
         << "<script>"
         << "var player=null,ready=false,volume=100,audioMuted=false,pendingSeek=null;"
         << "var generation=" << generation << ",videoId=" << juce::JSON::toString(videoId) << ";"
         << "var wantsPlay=" << (autoplay ? "true" : "false") << ";"
         << R"JS(
function ytmsg(func,args){
    var frame=document.getElementById('player');
    if(frame&&frame.contentWindow)
        frame.contentWindow.postMessage(JSON.stringify({event:'command',func:func,args:args||[]}),
                                        'https://www.youtube.com');
}
function applyVolume(){
    if(audioMuted||volume<=0){ytmsg('mute');}
    else{ytmsg('setVolume',[volume]);ytmsg('unMute');}
}
function play(){wantsPlay=true;ytmsg('playVideo');}
function pause(){wantsPlay=false;ytmsg('pauseVideo');}
function setVolume(v){volume=Math.max(0,Math.min(100,v));audioMuted=(volume<=0);applyVolume();}
function seek(s){pendingSeek=s;ytmsg('seekTo',[s,true]);if(ready)pendingSeek=null;}
function readPlaybackState(muted,expectedGeneration){
    if(expectedGeneration!==generation)return null;
    audioMuted=muted;
    applyVolume();
    if(!ready)return null;
    return JSON.stringify({generation:generation,videoId:videoId,muted:player.isMuted(),
                           position:player.getCurrentTime(),state:player.getPlayerState()});
}
function onYouTubeIframeAPIReady(){
    player=new YT.Player('player',{events:{onReady:function(){
        ready=true;
        applyVolume();
        if(pendingSeek!==null){player.seekTo(pendingSeek,true);pendingSeek=null;}
        if(wantsPlay)player.playVideo();else player.pauseVideo();
    }}});
}
)JS"
         << "</script><script src='https://www.youtube.com/iframe_api'></script></body></html>";

    return html;
}
