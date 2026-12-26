// SPDX-License-Identifier: Apache-2.0
#pragma once

class PowerManager;
namespace pikoo { struct AgentConfig; }
namespace pikoo::live_media {
bool busy();
void cancel();
using Radio = bool (*)(bool);
void check(PowerManager &power, const AgentConfig *config=nullptr, Radio radio=nullptr,bool activate=false,unsigned card_width=0);
}
