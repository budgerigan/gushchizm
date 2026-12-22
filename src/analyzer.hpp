#pragma once
#include "platform.hpp"
#include <array>
#include <complex>
#include <vector>
namespace gushchizm {
class Analyzer {
public:
    static constexpr int N=4096, bins=N/2, historyBands=128, columns=512;
    using Spectrum=std::array<float,bins+1>;
    using Slice=std::array<float,historyBands>;
    Analyzer();
    void reset();
    void feed(const Frame* pcm,std::size_t n);
    bool update(float dt);
    static int edge(int i,int groups);
    static float hz(int bin) { return bin*float(Rate)/N; }
    float band(int index,int total, bool peak=false) const;
    const Slice& past(int age) const;
    float level(int channel) const { return levels[channel]; }
    float maximum(int channel) const { return maxLevels[channel]; }
    const Spectrum& spectrum() const { return bars; }
    // Return a triggered view into the most recent audio window.
    const Frame* scope(int count) const;
private:
    std::array<Frame,N> ring{}, samples{};
    std::array<float,N> window{};
    std::array<std::complex<float>,N> fft{};
    std::array<std::complex<float>,bins> rotation{};
    Spectrum bars{},peaks{},hold{};
    std::array<float,2> levels{}, maxLevels{}, recent{};
    std::array<Slice,columns> history{};
    int pos=0, head=0;
    bool changed=false;
};
}
