#pragma once
// Motion Engine V2 — header-only, ring buffers pré-alocados, zero alocação no caminho crítico.
// Movimento contínuo (snapshots) e eventos discretos (ações) são canais separados.
// Nunca prevê ataque/roll: só locomoção é extrapolada.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstddef>
namespace dsr::player_mimic::motion {

// ---- Parâmetros padrão (ajustáveis por medição) ----
struct Tuning {
    int captureHz=45;                 // 30–60
    int moveHz=25,idleHz=8;           // 20–30 / 5–10
    int64_t extrapolateMaxMs=120;     // 100–150
    int64_t jitterMinMs=15,jitterMaxMs=150;
    float phaseMin=.95f,phaseMax=1.05f;
    float snapDistance=2.5f;          // acima disso, teleporte
    float reconcileTauMs=90.f;
};

// ---- Relógio monotônico sincronizado ----
// offset = menor (localRecv - remoteSend) numa janela: amostras de menor atraso.
class ClockSync {
public:
    void Observe(int64_t remoteSendMs,int64_t localRecvMs){
        if(remoteSendMs<0||localRecvMs<0||remoteSendMs>(int64_t(1)<<55)||localRecvMs>(int64_t(1)<<55))return;
        const int64_t d=localRecvMs-remoteSendMs;
        win_[head_++%win_.size()]=d;if(count_<win_.size())++count_;
        int64_t m=win_[0];for(size_t i=1;i<count_;++i)m=std::min(m,win_[i]);
        // deriva lenta: filtra para não "pular" o tempo visual
        offset_=ready_?offset_+std::clamp<int64_t>(m-offset_,-2,2):m;ready_=true;
    }
    bool Ready()const{return ready_;}
    int64_t ToLocal(int64_t remoteMs)const{
        if(remoteMs<0||remoteMs>(int64_t(1)<<55))return -1;
        return std::max<int64_t>(0,remoteMs+offset_);
    }
    int64_t Offset()const{return offset_;}
    // atraso instantâneo acima do mínimo = fila/jitter de rede
    int64_t QueueDelay(int64_t remoteSendMs,int64_t localRecvMs)const{
        if(!ready_||remoteSendMs<0||localRecvMs<0||remoteSendMs>(int64_t(1)<<55)||localRecvMs>(int64_t(1)<<55))return -1;
        return std::max<int64_t>(0,localRecvMs-remoteSendMs-offset_);
    }
    void Reset(){*this=ClockSync{};}
private:
    std::array<int64_t,16> win_{};size_t head_=0,count_=0;int64_t offset_=0;bool ready_=false;
};

// ---- Jitter buffer adaptativo (RFC3550 + slew limitado) ----
class AdaptiveDelay {
public:
    explicit AdaptiveDelay(const Tuning& t=Tuning{}):t_(t),delay_(float(t.jitterMinMs)*2){}
    void OnArrival(int64_t queueDelayMs,bool lostBefore,int64_t cadenceMs=0){
        if(queueDelayMs<0)return;
        const float sample=float(std::clamp<int64_t>(queueDelayMs,0,1000));
        const float d=seen_?std::fabs(sample-last_):0.f;
        age_=seen_?age_+(std::min(sample,70.f)-age_)*.125f:std::min(sample,70.f);
        if(cadenceMs>=15&&cadenceMs<=100)cadence_+=(float(cadenceMs)-cadence_)*.125f;
        last_=sample;seen_=true;
        jitter_+= (d-jitter_)*(1.f/16.f);
        if(lostBefore)lossBoost_=std::min(40.f,lossBoost_+12.f);else lossBoost_*=.97f;
        const float target=std::clamp(jitter_*2.5f+10.f+lossBoost_,float(t_.jitterMinMs),float(t_.jitterMaxMs));
        // sobe rápido (evita underrun), desce devagar (evita variação visível)
        delay_+=target>delay_?std::min(target-delay_,8.f):-std::min(delay_-target,1.f);
    }
    int64_t DelayMs()const{return int64_t(delay_+.5f);}
    // Budget only the observed queue age, half a capture period and jitter.
    // Sparse idle heartbeats do not inflate the active motion budget.
    int64_t PresentationDelayMs()const{
        return std::clamp<int64_t>(int64_t(age_+cadence_*.5f+delay_+.5f),40,150);
    }
    float Jitter()const{return jitter_;}
private:
    Tuning t_;float delay_,jitter_=0,last_=0,lossBoost_=0,age_=0,cadence_=1000.f/24.f;bool seen_=false;
};

// Presentation time advances monotonically within a session. Delay changes
// adjust its speed instead of rewinding already presented motion.
class PresentationClock {
public:
    int64_t Advance(int64_t now,int64_t delay){
        if(now<0||now>(int64_t(1)<<55))return presented_;
        const int64_t target=std::max<int64_t>(0,now-std::clamp<int64_t>(delay,0,150));
        if(!ready_){ready_=true;last_=now;presented_=target;return presented_;}
        if(now<=last_)return presented_;
        const int64_t dt=now-last_;last_=now;
        if(dt>1000){presented_=std::max(presented_,target);return presented_;}
        const int64_t step=std::clamp<int64_t>(target-presented_,0,dt+std::max<int64_t>(1,dt/2));
        presented_=std::min(now,presented_+step);
        return presented_;
    }
    void Reset(){*this=PresentationClock{};}
private:
    int64_t last_=0,presented_=0;bool ready_=false;
};

// Small clock reconstruction regressions are not world discontinuities.
inline int64_t NormalizeSampleTime(int64_t raw,int64_t previous,int64_t receipt,int64_t receiptGap){
    if(raw>previous||previous-raw>75)return raw;
    const auto step=std::clamp<int64_t>(receiptGap,15,60);
    return std::max(previous+1,std::min(receipt,previous+step));
}
inline float SmoothingAlpha(float dt,float tau){
    return 1.f-std::exp(-std::clamp(dt,0.f,.1f)/tau);
}

struct Vec3{float x=0,y=0,z=0;};
struct Quat{float x=0,y=0,z=0,w=1;};
inline Vec3 operator+(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec3 operator-(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec3 operator*(Vec3 a,float s){return {a.x*s,a.y*s,a.z*s};}
inline float Len(Vec3 a){return std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z);}

inline Quat Slerp(Quat a,Quat b,float t){
    float d=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;
    if(d<0){b={-b.x,-b.y,-b.z,-b.w};d=-d;}                 // caminho mais curto
    float s0,s1;
    if(d>.9995f){s0=1-t;s1=t;}                              // quase paralelos: nlerp
    else{const float th=std::acos(std::min(d,1.f)),sn=std::sin(th);s0=std::sin((1-t)*th)/sn;s1=std::sin(t*th)/sn;}
    Quat q{a.x*s0+b.x*s1,a.y*s0+b.y*s1,a.z*s0+b.z*s1,a.w*s0+b.w*s1};
    const float n=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);
    return n>1e-6f?Quat{q.x/n,q.y/n,q.z/n,q.w/n}:Quat{};
}
// Hermite cúbico: p0,p1 posições; v0,v1 velocidades (u/s); dt em segundos; t em [0,1].
inline Vec3 Hermite(Vec3 p0,Vec3 v0,Vec3 p1,Vec3 v1,float dt,float t){
    const float t2=t*t,t3=t2*t;
    const float h00=2*t3-3*t2+1,h10=t3-2*t2+t,h01=-2*t3+3*t2,h11=t3-t2;
    return p0*h00+v0*(h10*dt)+p1*h01+v1*(h11*dt);
}

struct Pose{
    int64_t t=0;          // tempo local (já convertido por ClockSync)
    uint32_t seq=0;
    Vec3 pos,vel;
    Quat rot;
    bool moving=false;
};

// Ring fixo de snapshots, ordenado por tempo. Duplicados e muito atrasados são descartados.
class SnapshotRing {
public:
    enum class Push{Accepted,Duplicate,Late,Invalid};
    Push Add(const Pose& p){
        const auto finite=[](Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);};
        const float norm=p.rot.x*p.rot.x+p.rot.y*p.rot.y+p.rot.z*p.rot.z+p.rot.w*p.rot.w;
        if(p.t<0||p.t>(int64_t(1)<<55)||!finite(p.pos)||!finite(p.vel)||!std::isfinite(norm)||norm<.25f||norm>4.f)return Push::Invalid;
        if(n_==kN&&p.t<=at(0).t)return Push::Late;
        for(size_t i=0;i<n_;++i)if(at(i).seq==p.seq)return Push::Duplicate;
        if(n_&&p.t<at(0).t-1000)return Push::Late;           // mais de 1 s atrás do mais antigo
        if(n_==kN){ // descarta o mais antigo
            start_=(start_+1)%kN;--n_;
        }
        size_t i=n_;
        auto normalized=p;
        const float inv=1.f/std::sqrt(norm);
        normalized.rot={p.rot.x*inv,p.rot.y*inv,p.rot.z*inv,p.rot.w*inv};
        buf_[(start_+n_)%kN]=normalized;++n_;
        while(i>0&&at(i-1).t>at(i).t){std::swap(buf_[(start_+i-1)%kN],buf_[(start_+i)%kN]);--i;}   // fora de ordem
        return Push::Accepted;
    }
    size_t Size()const{return n_;}
    const Pose& at(size_t i)const{return buf_[(start_+i)%kN];}
    const Pose& Newest()const{return at(n_-1);}
    void Clear(){n_=0;start_=0;}
    static constexpr size_t kN=32;
private:
    std::array<Pose,kN> buf_{};size_t start_=0,n_=0;
};

struct Sample{Pose pose;bool valid=false,extrapolated=false,held=false;};

// Amostra no tempo de render (já com atraso do jitter buffer). Extrapola só locomoção.
inline Sample SampleAt(const SnapshotRing& r,int64_t renderMs,const Tuning& t){
    Sample out;if(!r.Size()||renderMs<0||renderMs>(int64_t(1)<<55))return out;
    const auto& first=r.at(0);
    if(renderMs<=first.t){out.pose=first;out.valid=true;out.held=true;return out;}
    for(size_t i=0;i+1<r.Size();++i){
        const auto &a=r.at(i),&b=r.at(i+1);
        if(renderMs>=a.t&&renderMs<=b.t){
            const float dt=float(b.t-a.t)*.001f,u=b.t==a.t?1.f:float(renderMs-a.t)/float(b.t-a.t);
            if(Len(b.pos-a.pos)>t.snapDistance){out.pose=renderMs<b.t?a:b;out.valid=true;out.held=true;return out;}
            out.pose=a;out.pose.t=renderMs;out.pose.pos=Hermite(a.pos,a.vel,b.pos,b.vel,dt,u);
            const auto linear=a.pos*(1-u)+b.pos*u;
            if(!std::isfinite(Len(out.pose.pos-linear))||Len(out.pose.pos-linear)>Len(b.pos-a.pos)*.25f)out.pose.pos=linear;
            out.pose.vel=a.vel*(1-u)+b.vel*u;out.pose.rot=Slerp(a.rot,b.rot,u);
            out.pose.moving=a.moving||b.moving;out.valid=true;return out;
        }
    }
    const auto& n=r.Newest();                               // à frente do último snapshot
    const int64_t ahead=renderMs-n.t;
    out.pose=n;out.valid=true;
    if(!n.moving){out.held=true;return out;}                // parado: segura, não inventa movimento
    // Confidence is based only on observed locomotion, never action tokens.
    float confidence=.35f;
    if(r.Size()>=2){
        const auto& prev=r.at(r.Size()-2);
        const auto gap=n.t-prev.t;
        if(gap>=5&&gap<=250&&prev.moving&&Len(n.pos-prev.pos)<=t.snapDistance){
            const float speed=Len(n.vel),oldSpeed=Len(prev.vel);
            const float change=Len(n.vel-prev.vel);
            if(std::isfinite(speed)&&std::isfinite(oldSpeed)&&std::isfinite(change)){
                confidence=std::clamp(1.f-change/std::max(.25f,std::max(speed,oldSpeed)),0.f,1.f);
                if(speed<oldSpeed*.5f)confidence*=.5f;
                confidence*=std::clamp(100.f/float(gap),0.f,1.f);
            }
        }else confidence=0.f;
    }
    const auto horizon=int64_t(float(std::clamp<int64_t>(t.extrapolateMaxMs,0,150))*confidence);
    const int64_t ms=std::clamp<int64_t>(ahead,0,horizon);
    const auto displacement=n.vel*(float(ms)*.001f);
    if(!std::isfinite(Len(displacement))||Len(displacement)>t.snapDistance){out.held=true;return out;}
    out.pose.pos=n.pos+displacement;out.pose.t=n.t+ms;
    out.extrapolated=ms>0;out.held=ahead>horizon;
    return out;
}

// Reconciliação suave: o erro visual decai exponencialmente, nunca "puxa" de uma vez.
struct Reconciler{
    Vec3 offset;
    // visual = alvo + offset; chame a cada frame com o alvo novo.
    Vec3 Step(Vec3 visual,Vec3 target,float dtMs,const Tuning& t){
        const Vec3 err=visual-target;
        if(!std::isfinite(Len(err))||Len(err)>t.snapDistance){offset={};return target;}       // teleporte real
        offset=err;
        const float k=std::exp(-std::clamp(std::isfinite(dtMs)?dtMs:0.f,0.f,100.f)/std::max(1.f,t.reconcileTauMs));
        offset=offset*k;
        return target+offset;
    }
};

// Frequência adaptativa de snapshots (envio). lod: 0 perto .. 2 longe.
inline int SnapshotHz(const Tuning& t,float speed,float turnRadPerSec,bool actionPending,int lod){
    if(actionPending)return t.moveHz;
    const bool moving=speed>.15f||std::fabs(turnRadPerSec)>.5f;
    int hz=moving?t.moveHz:t.idleHz;
    if(moving&&(speed>4.f||std::fabs(turnRadPerSec)>3.f))hz=std::min(30,hz+5);   // direção muda rápido
    return std::max(5,hz>>std::clamp(lod,0,2));
}
// Correção de fase só em loop validado. Retorna multiplicador de velocidade da animação.
inline float PhaseRate(float errorSec,bool loopValidated,const Tuning& t){
    if(!loopValidated||!std::isfinite(errorSec)||std::fabs(errorSec)<.045f)return 1.f;
    return std::clamp(1.f+errorSec*.25f,t.phaseMin,t.phaseMax);
}

// ---- Canal rápido de ações (eventos discretos) ----
// Envio imediato; cada pacote leva as últimas 3 ações não confirmadas (redundância contra perda).
struct ActionMsg{uint32_t seq=0;int32_t token=-1,clip=-1;uint8_t layer=0;int64_t at=0;};
class ActionSender {
public:
    uint32_t Push(int32_t token,int32_t clip,uint8_t layer,int64_t now){
        const uint32_t s=++seq_;const auto i=s%ring_.size();
        ring_[i]={s,token,clip,layer,now};pending_[i]=true;return s;
    }
    size_t Fill(std::array<ActionMsg,3>& out,int64_t now,int64_t maxAgeMs=300)const{
        size_t n=0;
        if(now<0||maxAgeMs<0)return 0;
        for(size_t back=0;back<ring_.size()&&n<out.size();++back){
            const uint32_t s=seq_-uint32_t(back);const auto i=s%ring_.size();
            const auto& m=ring_[i];
            if(pending_[i]&&m.seq==s&&m.at>=0&&now>=m.at&&now-m.at<=maxAgeMs)out[n++]=m;
        }
        return n;
    }
    // Selective acknowledgement: only explicitly received sequences retire.
    void AckSelective(uint32_t top,uint64_t bits){
        if(!(bits&1)||uint32_t(seq_-top)>=0x80000000u)return;
        for(size_t i=0;i<ring_.size();++i){
            if(!pending_[i])continue;
            const uint32_t back=top-ring_[i].seq;
            if(back<64&&(bits&(uint64_t(1)<<back)))pending_[i]=false;
        }
    }
    // Preserve the legacy cumulative API for existing callers.
    void Ack(uint32_t s){
        if(uint32_t(seq_-s)>=0x80000000u)return;
        for(size_t i=0;i<ring_.size();++i)
            if(pending_[i]&&uint32_t(s-ring_[i].seq)<0x80000000u)pending_[i]=false;
    }
    void Reset(){*this=ActionSender{};}
private:
    std::array<ActionMsg,16> ring_{};
    std::array<bool,16> pending_{};
    uint32_t seq_=0;
};
// Janela de recepção: duplicado, atrasado e fora de ordem rejeitados por bitmap de 64.
class ReceiveWindow {
public:
    enum class Verdict{New,Duplicate,TooOld};
    Verdict Accept(uint32_t seq){
        if(!init_){init_=true;top_=seq;bits_=1;return Verdict::New;}
        if(seq!=top_&&uint32_t(seq-top_)<0x80000000u){const uint32_t sh=seq-top_;bits_=sh>=64?0:bits_<<sh;bits_|=1;top_=seq;return Verdict::New;}
        const uint32_t back=top_-seq;
        if(back>=64)return Verdict::TooOld;
        const uint64_t bit=uint64_t(1)<<back;
        if(bits_&bit)return Verdict::Duplicate;
        bits_|=bit;return Verdict::New;     // chegou fora de ordem, mas inédito: o ledger decide se é Stale
    }
    bool AckState(uint32_t& top,uint64_t& bits)const{
        if(!init_)return false;
        top=top_;bits=bits_;return true;
    }
    void Reset(){*this=ReceiveWindow{};}
private:
    uint32_t top_=0;uint64_t bits_=0;bool init_=false;
};
} // namespace dsr::player_mimic::motion
