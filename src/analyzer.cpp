#include "analyzer.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
namespace gushchizm {
Analyzer::Analyzer() {
    for (int i=0;i<N;++i) {
        float a=2*std::numbers::pi_v<float>*i/N;
        window[i]=0.5f-0.5f*std::cos(a);
        if (i<bins) rotation[i]={std::cos(a),-std::sin(a)};
    }
}
void Analyzer::reset() {
    ring.fill({}); samples.fill({}); bars.fill(0); peaks.fill(0); hold.fill(0);
    levels.fill(0); maxLevels.fill(0); recent.fill(0); history.fill({});
    traces.fill({}); traceHead=0;
    changed=false; pos=head=0; updates=0;
}
void Analyzer::feed(const Frame* pcm,std::size_t n) {
    for (std::size_t i=0;i<n;++i) {
        Frame f=pcm[i];
        if (!std::isfinite(f.l)) f.l=0;
        if (!std::isfinite(f.r)) f.r=0;
        recent[0]=std::max(recent[0],std::abs(f.l));
        recent[1]=std::max(recent[1],std::abs(f.r));
        ring[pos]=f;
        pos=(pos+1)%N;
    }
    changed |= n!=0;
}
bool Analyzer::update(float dt) {
    if (!changed) return false;
    changed=false;
    dt=std::clamp(dt,0.001f,0.2f);
    for (int c=0;c<2;++c) {
        levels[c]=std::max(recent[c],levels[c]*std::exp(-dt*9.f));
        maxLevels[c]=std::max(levels[c],maxLevels[c]*std::exp(-dt*1.6f));
        recent[c]=0;
    }
    // A single complex transform packs L in the real part and R in the imaginary part.
    for (int i=0;i<N;++i) {
        Frame f=samples[i]=ring[(pos+i)%N];
        fft[i]={f.l*window[i],f.r*window[i]};
    }
    for (int i=1,j=0;i<N;i++) {
        int mask=N>>1;
        while (mask & j) { j^=mask; mask>>=1; }
        j|=mask;
        if (i<j) std::swap(fft[i],fft[j]);
    }
    for (int size=2;size<=N;size*=2) {
        for (int i=0;i<N;i+=size) for (int k=0;k<size/2;++k) {
            auto a=fft[i+k], b=fft[i+k+size/2]*rotation[k*(N/size)];
            fft[i+k]=a+b;
            fft[i+k+size/2]=a-b;
        }
    }
    // A linear slope in dB keeps the decay independent of signal strength.
    constexpr float release=120.f/72.f;
    constexpr float peakHold=.24f;
    for (int i=1;i<=bins;++i) {
        // Averaging powers at positive and negative frequencies cancels cross terms,
        // including for L = -R. Hann coherent gain = 1/2.
        float power=(std::norm(fft[i])+std::norm(fft[N-i]))*(4.f/(N*N));
        float db=10*std::log10(std::max(1e-12f,power));
        float v=std::clamp(1.f+db/72.f,0.f,1.f);
        bars[i]=std::max(v,bars[i]-dt*release);
        if (v>=peaks[i]) { peaks[i]=v; hold[i]=peakHold; }
        else {
            // Held markers accelerate gently after the hold interval.
            hold[i]=std::max(-.5f,hold[i]-dt);
            float speed=hold[i]>0 ? 0.f : .3f-hold[i]*1.3f;
            peaks[i]=std::max(bars[i],peaks[i]-dt*speed);
        }
    }
    traceHead=(traceHead+1)%trailLength;
    std::copy_n(scope(traceSamples),traceSamples,traces[traceHead].begin());
    ++updates;
    head=(head+1)%columns;
    for (int i=0;i<historyBands;++i) history[head][i]=band(i,historyBands);
    return true;
}
int Analyzer::edge(int i,int groups) {
    // At low frequencies one bin per band avoids duplicate bass bars.
    // The remaining bins follow an exponential scale up to 20 kHz.
    constexpr int top=int(20000.0*N/Rate)+1;
    float u=float(i)/groups;
    return 2+i+int(std::lround((top-2-groups)*std::expm1(6.f*u)/std::expm1(6.f)));
}
float Analyzer::band(int index,int total,bool peak) const {
    int a=edge(index,total), b=edge(index+1,total);
    const auto& s=peak ? peaks : bars;
    return *std::max_element(s.begin()+a,s.begin()+b);
}
const Analyzer::Slice& Analyzer::past(int age) const {
    return history[(head+columns-age%columns)%columns];
}
const Frame* Analyzer::scope(int count) const {
    count=std::clamp(count,1,N);
    int end=N-count;
    float greatest=0;
    for (int i=end;i<N;i++) greatest=std::max(greatest,std::abs(samples[i].l));
    int channel=greatest<0.003f ? 1 : 0;
    auto value=[this,channel](int i) {return channel ? samples[i].r : samples[i].l;};
    for (int i=end;i>std::max(0,end-960);--i)
        if (value(i-1)<=0 && value(i)>0) return samples.data()+i;
    return samples.data()+end;
}
}
