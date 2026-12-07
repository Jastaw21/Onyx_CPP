//
// Created by jacks on 08/02/2026.
//

#ifndef ONYXCPP_TIMECONTROL_H
#define ONYXCPP_TIMECONTROL_H

struct TimeControl {
    int wtime;
    int btime;
    int winc;
    int binc;
    int movestogo;
    int movetime = 0; // fixed time for this move in ms, 0 = not set
    bool isTimed() const{
        return wtime >0 || btime >0 || movetime > 0;
    }
};

#endif //ONYXCPP_TIMECONTROL_H