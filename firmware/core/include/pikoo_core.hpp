#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <memory>
#include <new>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace pikoo {
// A producer may refill a queue while it is consumed. Always return control to
// receive/cancel handling instead of draining an indefinitely nonempty stream.
template<class Pop,class Consume>
unsigned pump_bounded(unsigned limit,Pop pop,Consume consume) {
  unsigned count=0;
  while(count<limit&&pop()){consume();++count;}
  return count;
}
// Platform-neutral code shared by ESP32 and desktop fault-injection tests.
class Playback {
public:
  // The measured device receive trace contains a 929 ms inter-packet interval.
  // Keep enough speech ahead of the DAC before starting, without waiting
  // indefinitely for a short or stalled response. Completed replies bypass it.
  static constexpr size_t InitialSamples = 24000 * 900 / 1000;
  static constexpr uint64_t MaxInitialWaitMs = 1500;
  // A measured ordinary response filled the old 8 s queue (7960 + 80 ms).
  // Decoded PCM lives in PSRAM. Bound bursts to 1.44 MB, not an unbounded
  // stream; cancellation clears it immediately and startup remains 900 ms.
  static constexpr size_t MaxQueuedSamples = 24000 * 30;
  enum class AppendError { None, Invalid, Rejected, Completed, Capacity, Metadata };
  struct Chunk {
    std::string id;
    std::vector<int16_t> pcm;
    uint32_t epoch;
    unsigned sample_rate = 24000;
    uint32_t observation = 0; // nonzero only for voiced photo playback
  };
  static constexpr size_t BlockSamples = 4096;
  static constexpr size_t MaxDescriptors = 4096;
  static constexpr size_t PacketSamples = 24576;
  explicit Playback(size_t max_samples = MaxQueuedSamples)
      : limit_(std::min(max_samples, MaxQueuedSamples)),
        blocks_((limit_+BlockSamples-1)/BlockSamples) {}
  bool set_sample_rate(unsigned rate) {
    if ((rate != 16000 && rate != 24000) || (rate != rate_ && busy())) return false;
    rate_ = rate;return true;
  }
  unsigned sample_rate() const { return rate_; }
  size_t initial_samples() const { return rate_ * 900 / 1000; }
  size_t milliseconds(size_t samples) const { return samples * 1000 / rate_; }
  void announce(const std::string &id) {
    if (!id.empty() && id.size() <= 128 && known_.size() < 32 && !rejected(id))
      known_.insert(id);
  }
  void reject(const std::string &id) {
    if (!id.empty() && id.size() <= 128)
      rejected_.insert(id);
  }
  bool append(const std::string &id, const int16_t *data, size_t count,
              uint32_t observation = 0) {
    append_error_=AppendError::None;
    if (id.empty() || id.size() > 128 || !count || !data) {
      append_error_=AppendError::Invalid;return false;
    }
    if(rejected_.count(id)){append_error_=AppendError::Rejected;return false;}
    auto it = responses_.find(id);
    if(it!=responses_.end()&&it->second.done){append_error_=AppendError::Completed;return false;}
    const size_t capacity=std::min(limit_,size_t(rate_)*30);
    if(count>capacity-queued_){append_error_=AppendError::Capacity;return false;}
    // Bound metadata as well as PCM. The caller closes pathological sessions.
    if (it == responses_.end() && responses_.size() >= 32) {
      append_error_=AppendError::Metadata;return false;
    }
    // Reserve all pages before publishing even the first descriptor.
    // The PSRAM pool is lazy, bounded and retained across packets.
    if ((count+PacketSamples-1)/PacketSamples > MaxDescriptors-queue_.size()) {
      append_error_ = AppendError::Metadata;
      return false;
    }
    size_t pos = (head_+queued_)%limit_;
    for(size_t left=count; left;) {
      auto &block = blocks_[pos/BlockSamples];
      if (!block) block.reset(new(std::nothrow) int16_t[BlockSamples]);
      if (!block) { append_error_ = AppendError::Capacity; return false; }
      auto n = std::min({left,BlockSamples-pos%BlockSamples,limit_-pos});
      std::copy_n(data+count-left,n,block.get()+pos%BlockSamples);
      left -= n;
      pos = (pos+n)%limit_;
    }
    responses_[id].remaining += count;
    for(size_t left=count;left;) {
      auto n=std::min(left,PacketSamples);
      queue_.push_back({id,n,observation});
      left-=n;
    }
    queued_ += count;
    return true;
  }
  void done(const std::string &id) {
    auto i = responses_.find(id);
    if (i != responses_.end()) {
      i->second.done = true;
    } else {
      known_.erase(id);
      reject(id);
    }
  }
  bool take(Chunk &out,size_t initial_samples=0,uint64_t now_ms=0,uint64_t max_buffer_ms=200,bool continuous=false) {
    if (queue_.empty()) {
      if(continuous)for(auto &p:responses_)if(!p.second.remaining){p.second.started=false;p.second.buffering=false;}
      return false;
    }
    auto &response=responses_.at(queue_.front().id);
    if(initial_samples&&!response.started&&!response.done&&response.remaining<initial_samples) {
      // Some responses begin with a one-sample silent marker hundreds of ms
      // before speech. It cannot sustain playback: start the fallback timer
      // only once at least 10 ms of PCM is available. Keep the marker queued.
      if(response.remaining<std::min<size_t>(initial_samples,rate_/100))return false;
      if(!response.buffering){response.buffering=true;response.buffered_at=now_ms;}
      if(now_ms<response.buffered_at||now_ms-response.buffered_at<max_buffer_ms)return false;
    }
    auto &entry=queue_.front();
    out.id=std::move(entry.id);
    out.epoch=epoch_;
    out.sample_rate=rate_;
    out.observation=entry.observation;
    out.pcm.resize(entry.samples);
    for(size_t pos=0; pos<entry.samples;) {
      auto n=std::min({entry.samples-pos,BlockSamples-head_%BlockSamples,limit_-head_});
      std::copy_n(blocks_[head_/BlockSamples].get()+head_%BlockSamples,n,out.pcm.data()+pos);
      head_=(head_+n)%limit_;
      pos+=n;
    }
    queue_.pop_front();
    queued_ -= out.pcm.size();
    return true;
  }
  bool started(const Chunk &c) {
    auto i = responses_.find(c.id);
    if (c.epoch != epoch_ || i == responses_.end() || i->second.started)
      return false;
    i->second.started = true;
    return true;
  }
  // Call only after the hardware has consumed the chunk, not when enqueued.
  void drained(const Chunk &c) { drained(c.id, c.pcm.size(), c.epoch); }
  void drained(const std::string &id, size_t samples, uint32_t epoch) {
    auto i = responses_.find(id);
    if (epoch == epoch_ && i != responses_.end())
      i->second.remaining -= std::min(i->second.remaining, samples);
  }
  std::vector<std::string> completed() {
    std::vector<std::string> ids;
    for (auto i = responses_.begin(); i != responses_.end();) {
      if (i->second.done && !i->second.remaining) {
        known_.erase(i->first);
        ids.push_back(i->first);
        rejected_.insert(i->first);
        i = responses_.erase(i);
      } else
        ++i;
    }
    return ids;
  }
  std::vector<std::string> cancel() {
    ++epoch_;
    rejected_.insert(known_.begin(), known_.end());
    known_.clear();
    std::vector<std::string> ids;
    for (const auto &p : responses_) {
      ids.push_back(p.first);
      rejected_.insert(p.first);
    }
    responses_.clear();
    queue_.clear();
    queued_ = head_ = 0;
    return ids;
  }
  void reset() {
    cancel();
    rejected_.clear();
    for (auto &slot : blocks_) slot.reset();
  }
  uint32_t epoch() const { return epoch_; }
  bool busy() const { return !responses_.empty(); }
  bool rejected(const std::string &id) const { return rejected_.count(id); }
  bool exhausted() const { return rejected_.size() >= 1024; }
  size_t queued() const { return queued_; }
  size_t in_flight() const { size_t n=0;for(const auto &p:responses_)n+=p.second.remaining;return n; }
  AppendError append_error() const { return append_error_; }

private:
  struct Response {
    size_t remaining = 0;
    bool done = false;
    bool started = false;
    bool buffering = false;
    uint64_t buffered_at = 0;
  };
  size_t limit_, queued_ = 0;
  unsigned rate_ = 24000;
  uint32_t epoch_ = 0;
  AppendError append_error_=AppendError::None;
  struct Descriptor { std::string id; size_t samples; uint32_t observation; };
  std::deque<Descriptor> queue_;
  size_t head_ = 0;
  std::vector<std::unique_ptr<int16_t[]>> blocks_;
  std::map<std::string, Response> responses_;
  std::set<std::string> rejected_, known_;
};

// 24 -> 16 kHz rational FIR resampler. Filter at 48 kHz, 2x interpolation,
// then 3x decimation. State crosses packet boundaries; no pitch change.
class Resampler {
public:
  Resampler() {
    double sum = 0;
    for (int i = 0; i < 63; ++i) {
      const double x = i - 31, fc = 0.15;
      double h = (x == 0 ? 2 * fc : std::sin(2 * M_PI * fc * x) / (M_PI * x));
      h *= 0.42 - 0.5 * std::cos(2 * M_PI * i / 62) +
           0.08 * std::cos(4 * M_PI * i / 62);
      taps_[i] = h;
      sum += h;
    }
    for (auto &t : taps_)
      t *= 2 / sum;
  }
  void reset() {
    history_.fill(0);
    cursor_ = phase_ = 0;
  }
  std::vector<int16_t> process(const int16_t *pcm, size_t n) {
    std::vector<int16_t> out;
    process(pcm, n, out);
    return out;
  }
  void process(const int16_t *pcm, size_t n, std::vector<int16_t> &out) {
    out.clear();
    out.reserve((n * 2 + 2) / 3);
    for (size_t i = 0; i < n; ++i)
      for (int up = 0; up < 2; ++up) {
        history_[cursor_] = up == 0 ? pcm[i] : 0;
        if (phase_ == 0) {
          float v = 0;
          // Half the interpolated history is zero. Select the active phase,
          // and wrap by subtraction instead of dividing inside every FIR tap.
          size_t at = (cursor_ + 63 - up) % 63;
          for (size_t k = up; k < 63; k += 2) {
            v += taps_[k] * history_[at];
            at = at >= 2 ? at - 2 : at + 61;
          }
          out.push_back(static_cast<int16_t>(std::clamp(v, -32768.f, 32767.f)));
        }
        cursor_ = (cursor_ + 1) % 63;
        phase_ = (phase_ + 1) % 3;
      }
  }

private:
  std::array<float, 63> taps_{};
  std::array<int16_t, 63> history_{};
  size_t cursor_ = 0, phase_ = 0;
};

class Session {
public:
  enum class State {
    Idle,
    Connecting,
    Listening,
    Speaking,
    Thinking,
    Muted,
    Offline,
    Occupied,
    AuthError
  };
  State state = State::Idle;
  uint64_t last_activity = 0;
  bool ready = false;
  void wake(uint64_t now) {
    if (state == State::Muted || state == State::AuthError)
      return;
    state = State::Connecting;
    ready = false;
    last_activity = now;
  }
  void voice_ready(uint64_t now) {
    if (state == State::Connecting) {
      ready = true;
      state = State::Listening;
      last_activity = now;
    }
  }
  void mute() {
    ready = false;
    state = State::Muted;
  }
  void stop() {
    ready = false;
    state = State::Idle;
  }
  bool upload() const {
    return ready && (state == State::Listening || state == State::Speaking ||
                     state == State::Thinking);
  }
  bool idle_due(uint64_t now, bool playback, bool companion = false) const {
    return !companion && upload() && !playback && now >= last_activity &&
           now - last_activity >= 30000;
  }
};
} // namespace pikoo
