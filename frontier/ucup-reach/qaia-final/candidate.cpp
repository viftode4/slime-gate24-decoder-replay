#pragma GCC optimize("O3")
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <unordered_set>
#include <vector>
using namespace std;

struct Reader {
    char buffer[1<<16];
    size_t pos=0, len=0;
    int next() {
        if (pos == len) {
            len=fread(buffer,1,sizeof(buffer),stdin);
            pos=0;
            if (!len) return EOF;
        }
        return (unsigned char)buffer[pos++];
    }
    void token(char *dest) {
        int c;
        do c=next(); while (c!=EOF && c<=32);
        while (c>32) { *dest++=char(c); c=next(); }
        *dest=0;
    }
    int binary() {
        int c;
        do c=next(); while (c!=EOF && c<=32);
        return c=='1';
    }
};

struct Term {
    vector<int> vars;
    int kind, bit;
};

struct Redundant {
    vector<int> difference, shared;
};

struct Code {
    int n, k, batch, size;
    float snr;
    bool systematic, identity_parity;
    vector<vector<int>> checks, monomial;
    vector<Term> terms;
    vector<Redundant> redundant;

    void make_redundant() {
        vector<vector<int>> adjacent(n);
        for (int c=0;c<n-k;++c) for (int i:checks[c]) adjacent[i].push_back(c);
        unordered_set<uint64_t> seen;
        for (const auto &neighborhood:adjacent) {
            for (size_t left=0;left<neighborhood.size();++left) {
                for (size_t right=left+1;right<neighborhood.size();++right) {
                    const int a=neighborhood[left], b=neighborhood[right];
                    if (!seen.insert(uint64_t(a)*(n-k)+b).second) continue;
                    Redundant row;
                    set_symmetric_difference(checks[a].begin(),checks[a].end(),
                                             checks[b].begin(),checks[b].end(),back_inserter(row.difference));
                    if (row.difference.size()<2) continue;
                    set_intersection(checks[a].begin(),checks[a].end(),checks[b].begin(),checks[b].end(),
                                     back_inserter(row.shared));
                    redundant.push_back(move(row));
                }
            }
        }
    }

    void read(Reader &in, bool reduce) {
        char word[128];
        in.token(word); n=atoi(word);
        in.token(word); k=atoi(word);
        in.token(word); batch=atoi(word);
        in.token(word); snr=strtof(word,nullptr);
        checks.resize(n-k);
        identity_parity=true;
        for (int c=0;c<n-k;++c) {
            for (int i=0;i<n;++i) {
                bool include=in.binary();
                if (include) checks[c].push_back(i);
                if (i>=k && include!=(i==k+c)) identity_parity=false;
            }
        }
        systematic=identity_parity && reduce;
        size=systematic?k:n;
        monomial.resize(n);
        for (int i=0;i<n;++i) {
            if (i<size) monomial[i]={i};
            else {
                const auto &row=checks[i-k];
                monomial[i].assign(row.begin(),row.end()-1);
            }
            terms.push_back({monomial[i],0,i});
        }
        for (int i=0;i+1<n;i+=2) {
            vector<int> product;
            set_symmetric_difference(monomial[i].begin(),monomial[i].end(),
                                     monomial[i+1].begin(),monomial[i+1].end(),
                                     back_inserter(product));
            terms.push_back({move(product),1,i});
        }
        if (!systematic) {
            for (int c=0;c<n-k;++c) terms.push_back({checks[c],2,k+c});
        }
    }
};

static uint32_t random_int(uint32_t &state) {
    state ^= state<<13;
    state ^= state>>17;
    state ^= state<<5;
    return state;
}
static float uniform(uint32_t &state) {
    return int(random_int(state)>>8)*(1.f/8388608)-1.f;
}

// Four knots are interpolated across the 50 unfolded SB layers.
struct Schedule {
    int trajectories=6, steps=50;
    float init=.9f, jitter=.025f, qam=.35f, soft=.02f, vote=.0f;
    int method=0;
    bool reduce=true;
    float lambda=3.f, saturation=4.f;
    float release=0.f, precondition=1.f, pressure=0.f, smooth=1.f;
    float reaction=0.f, readout=0.f, redundancy=0.f, nonlinear=0.f;
    float parity_reliability=0.f;
    float pinning=0.f, pinning_floor=5.f, pinning_release=1.f;
    float parity_ramp=0.f, saturation_ramp=0.f;
    float local_vote=0.f;
    float parity_amplitude_power=1.f;
    array<float,4> mass={.42f,.25f,.10f,.025f};
    array<float,4> drag={.6f,.68f,.57f,.43f};
    array<float,4> gain={.27f,.32f,.38f,.46f};
    array<float,4> noise={.16f,.12f,.06f,.012f};
};
struct Layer {float mass,drag,gain,noise;};
static float interpolate(const array<float,4> &values, float t) {
    int i=min(2,int(t));
    return values[i]+(t-i)*(values[i+1]-values[i]);
}

struct Interaction {
    const int *variables;
    int degree;
    float weight;
    bool constraint;
};

class PamSelector {const Code &code;
    const double scale;
    vector<array<double, 4>> costs;
    vector<bool> candidate;
    double best_cost = 0;

public:
    vector<bool> best;

    explicit PamSelector(const Code &c)
        : code(c), scale(.1 * pow(10., .1 * c.snr)), costs(c.n / 2),
          candidate(c.n), best(c.n) {}

    bool reset(const vector<double> &llrs, const vector<bool> &vote) {
        const double bias = 8 * scale;
        for (size_t symbol = 0; symbol < costs.size(); ++symbol) {
            const size_t i = 2 * symbol;
            const double z = copysign(acosh(.5 * (exp(max(0., llrs[i + 1] + bias)) + 1)), llrs[i]);
            const double recovered = z + log1p(exp(z - bias)) - log1p(exp(-z - bias));
            if (!isfinite(recovered) || abs(recovered - llrs[i]) > .03 + .003 * abs(llrs[i]))
                return false;
            const double y = z / (4 * scale);
            auto objective = [&](int bits) {
                const int level = (bits & 1 ? -1 : 1) * (bits & 2 ? 1 : 3);
                const double error = level - y;
                return scale * error * error;
            };
            const double reference = objective(vote[i] + 2 * vote[i + 1]);
            for (int bits = 0; bits < 4; ++bits) costs[symbol][bits] = objective(bits) - reference;
        }
        best = vote;
        best_cost = -1.;
        return true;
    }

    const vector<bool> &consider(const vector<bool> &hard) {
        for (int i = 0; i < code.k; ++i) candidate[i] = hard[i];
        for (size_t check = 0; check < code.checks.size(); ++check) {
            bool parity = false;
            const auto &row = code.checks[check];
            for (size_t j = 0; j + 1 < row.size(); ++j) parity ^= candidate[row[j]];
            candidate[code.k + check] = parity;
        }
        double cost = 0;
        for (size_t symbol = 0; symbol < costs.size(); ++symbol)
            cost += costs[symbol][candidate[2 * symbol] + 2 * candidate[2 * symbol + 1]];
        if (cost < best_cost) {
            best_cost = cost;
            best = candidate;
        }
        return candidate;
    }
};

struct Decoder {
    const Code &code;
    const Schedule &schedule;
    vector<Layer> layers;
    vector<float> x, y, force, diagonal, spin, soft_inv, local, field, coupling, votes, tension, average, channel_anchor;
    vector<float> parity_spin, parity_inverse;
    vector<Interaction> interactions;
    vector<int> output, check_degree, violated_checks;

    Decoder(Code &c, const Schedule &s):code(c),schedule(s),x(c.size),y(c.size),
        force(c.size),diagonal(c.size),spin(c.size),soft_inv(c.size),local(c.size),
        field(c.n),coupling(c.n),votes(c.size),average(c.size),channel_anchor(c.size),
        parity_spin(c.size),parity_inverse(c.size),output(c.n),
        check_degree(c.size),violated_checks(c.size) {
        for (const auto &check : code.checks)
            for (int bit : check) ++check_degree[bit];
        for (int t=0;t<s.steps;++t) {
            float z=3.f*t/max(1,s.steps-1);
            layers.push_back({interpolate(s.mass,z),interpolate(s.drag,z),
                              interpolate(s.gain,z),interpolate(s.noise,z)});
        }
        interactions.reserve(c.terms.size());
        if (!c.systematic && s.redundancy>0.f) c.make_redundant();
    }

    void make_energy(const vector<float> &llr) {
        for (int i=0;i<code.n;++i) field[i]=0.5f*llr[i];
        fill(coupling.begin(),coupling.end(),NAN);
        const float noise_scale=0.1f*powf(10.f,code.snr*.1f);
        // Gray 4-PAM pairs use outer=0. The supplied amplitude LLR yields
        // log(cosh(6*c*z)/cosh(2*c*z))-8*c; invert it to recover the sample.
        int matches=0, inspected=0;
        const float amp_bias=8.f*noise_scale;
        for (int i=0;i+1<code.n;i+=2) {
            const float a=llr[i+1]+amp_bias;
            if (a<0.f || a>65.f) continue;
            const float z=copysignf(acoshf(0.5f*(expf(a)+1.f)),llr[i]);
            // Validate the demapper model from the other LLR of each pair.
            const float check=z+log1pf(expf(z-amp_bias))-log1pf(expf(-z-amp_bias));
            ++inspected;
            if (fabsf(check-llr[i])>.03f+.003f*fabsf(llr[i])) continue;
            ++matches;
            coupling[i]=z;
        }
        if (inspected>0 && matches*100>=inspected*98 && inspected*100>=code.n*48) {
            for (int i=0;i+1<code.n;i+=2) {
                const float z=coupling[i], blend=schedule.qam;
                if (!isfinite(z)) { coupling[i]=0.f; continue; }
                field[i]+=blend*(z-field[i]);
                field[i+1]+=blend*(-.5f*amp_bias-field[i+1]);
                coupling[i]=.5f*z*blend;
            }
        } else fill(coupling.begin(),coupling.end(),0.f);
        const float penalty=schedule.lambda*noise_scale+1.f;
        interactions.clear();
        fill(local.begin(),local.end(),0.f);
        fill(diagonal.begin(),diagonal.end(),0.f);
        for (const auto &term:code.terms) {
            float weight=term.kind==0?field[term.bit]:term.kind==1?coupling[term.bit]:penalty;
            if (term.kind==2 && code.identity_parity && schedule.parity_reliability!=0.f) {
                // Scale each systematic check using the reliability of its
                // dedicated parity observation, keeping a nonzero floor.
                const float reliability=.5f*fabsf(llr[term.bit]);
                const float relative=clamp((.5f+reliability)/(1.f+4.f*noise_scale),.30f,2.50f);
                weight*=1.f+schedule.parity_reliability*(relative-1.f);
            }
            if (weight==0.f || term.vars.empty()) continue;
            if (term.vars.size()==1) local[term.vars[0]]+=weight;
            else interactions.push_back({term.vars.data(),int(term.vars.size()),weight,term.kind==2});
            for (int i:term.vars) diagonal[i]+=fabsf(weight);
        }
        // Row products preserve the feasible spin assignments. Prefer pairs that
        // remove uncertain spins while retaining a well-observed combined check.
        if (schedule.redundancy>0.f && !code.redundant.empty()) {
            vector<float> uncertainty(code.n);
            for (int i=0;i<code.n;++i) uncertainty[i]=1.f/(1.f+fabsf(llr[i]));
            vector<pair<float,int>> candidates;
            candidates.reserve(code.redundant.size());
            for (size_t i=0;i<code.redundant.size();++i) {
                const auto &row=code.redundant[i];
                float retained=0.f, canceled=0.f;
                for (int j:row.difference) retained+=uncertainty[j];
                for (int j:row.shared) canceled+=uncertainty[j];
                const float quality=canceled/(.5f+retained*retained);
                candidates.emplace_back(quality,int(i));
            }
            const int count=min(int(candidates.size()),(code.n-code.k)/2);
            if (count<int(candidates.size())) nth_element(candidates.begin(),candidates.begin()+count,candidates.end(),greater<>());
            sort(candidates.begin(),candidates.begin()+count,greater<>());
            for (int j=0;j<count;++j) {
                const auto &candidate=candidates[j];
                const auto &row=code.redundant[candidate.second];
                const float weight=penalty*schedule.redundancy*min(1.f,2.f*candidate.first);
                interactions.push_back({row.difference.data(),int(row.difference.size()),weight,true});
                for (int bit:row.difference) diagonal[bit]+=weight;
            }
        }
        for (float &d:diagonal) d=1.f/powf(1.f+d,schedule.precondition);
    }

    float objective() const {
        float value=0.f;
        for (int i=0;i<code.size;++i) value+=local[i]*copysignf(1.f,x[i]);
        for (const auto &term:interactions) {
            float product=term.weight;
            for (int j=0;j<term.degree;++j) product*=copysignf(1.f,x[term.variables[j]]);
            value+=product;
        }
        return value;
    }

    const vector<int> &decode(const vector<float> &llr,uint32_t seed) {
        make_energy(llr);
        if (schedule.pinning!=0.f) {
            for (int i=0;i<code.size;++i) {
                const float certainty=clamp((fabsf(llr[i])-schedule.pinning_floor)*.2f,0.f,1.f);
                channel_anchor[i]=copysignf(certainty,llr[i]);
            }
        }
        fill(votes.begin(),votes.end(),0.f);
        float best=-INFINITY;
        vector<int> winner(code.size);
        vector<vector<float>> final;
        vector<float> merit;
        // Derive a separate random stream for each trajectory from the input.
        // Conditional draws inside one trajectory never affect another.
        uint32_t replica_seed=seed;
        for (int replica=0;replica<schedule.trajectories;++replica) {
            seed=random_int(replica_seed);
            tension.assign(interactions.size(),0.f);
            for (int i=0;i<code.size;++i) {
                const float channel=llr[i]*.5f;
                x[i]=schedule.init*channel/(1.f+fabsf(channel));
                x[i]=clamp(x[i]+schedule.jitter*uniform(seed),-.99f,.99f);
                y[i]=.06f*uniform(seed);
                average[i]=x[i];
            }
            for (size_t t=0;t<layers.size();++t) {
                const auto &layer=layers[t];
                // Cooling: gradually stop releasing checks already satisfied.
                const float release=schedule.release*(1.f-t/float(layers.size()-1));
                const float progress=t/float(layers.size()-1);
                // Vary the strength of the parity potential and the saturation
                // of the spin readout early in the 50-layer schedule.
                const float early=(1.f-progress)*(1.f-progress);
                const float parity_gain=1.f+schedule.parity_ramp*early;
                const float saturation=schedule.saturation*(1.f+schedule.saturation_ramp*early);
                const float pinning=schedule.pinning*clamp(1.f-schedule.pinning_release*progress,0.f,1.f);
                const float amplitude_power=schedule.parity_amplitude_power;
                const bool reshape_parity=amplitude_power!=1.f;
                memcpy(force.data(),local.data(),code.size*sizeof(float));
                for (int i=0;i<code.size;++i) {
                    const float mag=schedule.soft+(1.f-schedule.soft)*min(fabsf(x[i])*saturation,1.f);
                    spin[i]=copysignf(mag,x[i]);
                    soft_inv[i]=1.f/spin[i];
                    if (reshape_parity) {
                        // Preserve the binary-spin parity energy while
                        // attenuating forces from unsaturated neighboring spins.
                        const float reshaped=powf(mag,amplitude_power);
                        parity_spin[i]=copysignf(reshaped,x[i]);
                        parity_inverse[i]=1.f/parity_spin[i];
                    }
                }
                for (size_t j=0;j<interactions.size();++j) {
                    const auto &term=interactions[j];
                    float product=term.weight;
                    const bool transformed=reshape_parity && term.constraint;
                    const float *amplitudes=transformed ? parity_spin.data() : spin.data();
                    const float *inverse=transformed ? parity_inverse.data() : soft_inv.data();
                    for (int j=0;j<term.degree;++j) product*=amplitudes[term.variables[j]];
                    if (term.constraint) {
                        product*=parity_gain;
                        if (schedule.nonlinear>0.f)
                            product*=1.f-schedule.nonlinear*product/term.weight;
                        if (schedule.pressure>0.f) {
                            tension[j]=0.87f*tension[j]+(product<0.f ? 0.13f : 0.f);
                            product*=1.f+schedule.pressure*tension[j];
                        }
                        if (release>0.f && product>0.f && uniform(seed)<2.f*release-1.f) continue;
                    }
                    float variance=0.f;
                    if (schedule.reaction>0.f) {
                        for (int j=0;j<term.degree;++j) {
                            const float r=inverse[term.variables[j]];
                            variance+=r*r-1.f;
                        }
                    }
                    for (int j=0;j<term.degree;++j) {
                        const int i=term.variables[j];
                        const float r=inverse[i];
                        const float derivative=product*r;
                        const float response=schedule.reaction*product*derivative;
                        const float rest=max(0.f,variance-(r*r-1.f));
                        force[i]+=derivative-response*rest;
                    }
                }
                for (int i=0;i<code.size;++i) {
                    const float field=diagonal[i]*force[i];
                    const float stochastic=layer.noise*uniform(seed);
                    if (schedule.method==0) {
                        y[i]=layer.drag*y[i]-layer.mass*x[i]+layer.gain*field+stochastic;
                        x[i]+=y[i];
                        if (fabsf(x[i])>1.f) { x[i]=copysignf(1.f,x[i]); y[i]=0.f; }
                    } else {
                        // SimCIM: annealed linear optical gain, feedback, and wall saturation.
                        const float update=layer.mass*x[i]+layer.gain*field+stochastic;
                        float proposed=layer.drag*x[i]+update;
                        if (pinning!=0.f) {
                            const float anchor=channel_anchor[i];
                            const float strength=fabsf(pinning*anchor);
                            if (pinning>0.f)
                                proposed+=strength*(copysignf(1.f,anchor)-proposed);
                            else
                                proposed=x[i]+(1.f-strength)*(proposed-x[i]);
                        }
                        x[i]=schedule.smooth==1.f ? clamp(proposed,-1.f,1.f)
                                                 : clamp(proposed / (1.f+schedule.smooth*fabsf(proposed)),-1.f,1.f);
                    }
                    if (schedule.readout>0.f && t>=unsigned(schedule.steps/2))
                        average[i]+=schedule.readout*(x[i]-average[i]);
                }
            }
            if (schedule.readout>0.f) x.swap(average);
            float score=objective();
            if (score>best) {
                best=score;
                for (int i=0;i<code.size;++i) winner[i]=x[i]<0.f;
            }
            if (schedule.vote>0.f) { final.push_back(x); merit.push_back(score); }
        }
        if (!final.empty()) {
            for (size_t j=0;j<final.size();++j) {
                const float weight=expf((merit[j]-best)*schedule.vote);
                fill(violated_checks.begin(), violated_checks.end(), 0);
                for (const auto &check : code.checks) {
                    bool violated = false;
                    for (int bit : check) violated ^= final[j][bit] < 0.f;
                    if (violated)
                        for (int bit : check) ++violated_checks[bit];
                }
                for (int i=0;i<code.size;++i) {
                    const float nearby = float(violated_checks[i]) / max(1, check_degree[i]);
                    votes[i] += weight*expf(-schedule.local_vote*nearby)
                        *clamp(final[j][i]*2.f,-1.f,1.f);
                }
            }
            for (int i=0;i<code.size;++i) winner[i]=votes[i]<0.f;
        }
        copy(winner.begin(),winner.end(),output.begin());
        // The systematic parity block can be encoded directly from the final estimate.
        if (code.identity_parity) {
            for (int i=code.k;i<code.n;++i) {
                int parity=0;
                const auto &check=code.checks[i-code.k];
                for (auto j=check.begin();j!=check.end()-1;++j) parity^=output[*j];
                output[i]=parity;
            }
        }
        if (code.identity_parity && code.n % 2 == 0) {
            PamSelector selector(code);
            const vector<double> observations(llr.begin(), llr.end());
            const vector<bool> vote(output.begin(), output.end());
            if (selector.reset(observations, vote)) {
                vector<bool> endpoint(code.n);
                for (const auto &trajectory : final) {
                    for (int i = 0; i < code.k; ++i) endpoint[i] = trajectory[i] < 0.f;
                    selector.consider(endpoint);
                }
                copy(selector.best.begin(), selector.best.end(), output.begin());
            }
        }
        return output;
    }
};

int main() {
    Reader in;
    Code code;
    Schedule schedule;
    

    code.read(in,false);
    const int end=code.batch;
    // Four annealing knots per parameter fitted on published training frames.
    const int rate=(2*code.k<=code.n)?0:(3*code.k<=2*code.n)?1:2;
    switch (rate) {
    case 0:
        schedule.local_vote=12.f;
        // On wider half-rate matrices, attenuate incomplete parity products.
        if (code.n>=1944) schedule.parity_amplitude_power=1.25f;
        schedule.trajectories=6; schedule.steps=50;
        schedule.method=1; schedule.init=2.000000000f; schedule.jitter=0.018000000f;
        schedule.qam=1.000000000f; schedule.soft=0.051643554f; schedule.vote=0.271501361f;
        schedule.lambda=0.771994553f; schedule.saturation=2.347217537f;
        schedule.release=0.236113355f;
        schedule.precondition=0.450202858f;
        schedule.pressure=0.560328823f;
        schedule.smooth=0.367511922f;
        schedule.reaction=0.000000000f;
        schedule.readout=0.240000000f;
        schedule.redundancy=0.000000000f;
        schedule.nonlinear=0.000000000f;
        schedule.parity_reliability=0.300000000f;
        schedule.pinning=0.350000000f;
        schedule.pinning_floor=5.000000000f;
        schedule.pinning_release=2.000000000f;
        schedule.parity_ramp=-0.450000000f;
        schedule.saturation_ramp=0.300000000f;
        schedule.mass={-0.537358067f,-0.478522966f,-0.433696189f,-0.600000000f};
        schedule.drag={0.659111737f,0.577609148f,0.643127877f,0.825113355f};
        schedule.gain={0.572639716f,0.711789760f,0.351154592f,0.525814943f};
        schedule.noise={0.000200000f,0.000200000f,0.000200000f,0.000200000f};
        break;
    case 1:
        schedule.local_vote=4.f;
        schedule.trajectories=6; schedule.steps=50;
        schedule.method=1; schedule.init=0.589094161f; schedule.jitter=0.021000190f;
        schedule.qam=1.000000000f; schedule.soft=0.010800642f; schedule.vote=0.086625387f;
        schedule.lambda=0.600000000f; schedule.saturation=2.986210590f;
        schedule.release=0.537585573f;
        schedule.precondition=0.700334008f;
        schedule.pressure=2.400000000f;
        schedule.smooth=0.420972743f;
        schedule.reaction=0.025000000f;
        schedule.readout=0.090000000f;
        schedule.redundancy=0.650000000f;
        schedule.nonlinear=0.000000000f;
        schedule.parity_reliability=0.000000000f;
        schedule.pinning=0.000000000f;
        schedule.pinning_floor=5.000000000f;
        schedule.pinning_release=1.000000000f;
        schedule.parity_ramp=0.000000000f;
        schedule.saturation_ramp=0.000000000f;
        schedule.mass={-0.600000000f,-0.441948621f,-0.600000000f,-0.600000000f};
        schedule.drag={1.035969147f,0.819663562f,1.287535821f,0.748255089f};
        schedule.gain={0.772732051f,0.639324376f,1.003745112f,1.448483657f};
        schedule.noise={0.104426610f,0.074775119f,0.168769051f,0.060183456f};
        break;
    case 2:
        schedule.local_vote=1.f;
        schedule.trajectories=6; schedule.steps=50;
        schedule.method=1; schedule.init=2.000000000f; schedule.jitter=0.027961394f;
        schedule.qam=0.000000000f; schedule.soft=0.009938666f; schedule.vote=0.039242816f;
        schedule.lambda=1.827766117f; schedule.saturation=1.572509485f;
        schedule.release=0.102950705f;
        schedule.precondition=0.629902804f;
        schedule.pressure=0.549379897f;
        schedule.smooth=1.000000000f;
        schedule.reaction=0.000000000f;
        schedule.readout=0.090000000f;
        schedule.redundancy=0.000000000f;
        schedule.nonlinear=0.000000000f;
        schedule.parity_reliability=0.000000000f;
        schedule.pinning=0.000000000f;
        schedule.pinning_floor=5.000000000f;
        schedule.pinning_release=1.000000000f;
        schedule.parity_ramp=0.000000000f;
        schedule.saturation_ramp=0.000000000f;
        schedule.mass={-0.500658873f,-0.401553115f,-0.046943415f,-0.403284102f};
        schedule.drag={0.462241492f,0.250000000f,0.250000000f,0.287881102f};
        schedule.gain={0.504045903f,0.722354617f,0.456942080f,0.667944226f};
        schedule.noise={0.126456796f,0.054556101f,0.077202868f,0.124529706f};
        break;
    }
    Decoder decoder(code,schedule);
    vector<float> llr(code.n);
    char word[128];
    vector<char> line(2*code.n);
    for (int row=0;row<end;++row) {
        uint32_t seed=0x9e3779b9u;
        for (float &v:llr) {
            in.token(word); v=strtof(word,nullptr);
            uint32_t bits; memcpy(&bits,&v,sizeof(bits));
            seed=(seed^bits)*16777619u;
        }
        const auto &decoded=decoder.decode(llr,seed?seed:1u);
        for (int i=0;i<code.n;++i) { line[2*i]=char('0'+decoded[i]); line[2*i+1]=' '; }
        line.back()='\n';
        fwrite(line.data(),1,line.size(),stdout);
    }
}
