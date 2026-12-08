#ifndef ONYXCPP_CLIBOT_H
#define ONYXCPP_CLIBOT_H
#include "Options.h"
#include "SearchController.h"
#include "Searcher.h"
#include "UciParser.h"

template<typename... Ts>
struct Overloaded : Ts... {
    using Ts::operator()...;
};

template<typename... Ts>
Overloaded(Ts...) -> Overloaded<Ts...>;

class CliBot {
public:

    CliBot() : controller_(board_){
        Option lmrThreshold = {
                    .name = "lmrThreshold",
                    .value = 4,
                    .min = 1,
                    .max = 7,
                    .defaultValue = 4,
                    .isValid = true
                };
        options_.addOption(lmrThreshold);

        Option deepLMR = {
                    .name = "deepLMR",
                    .value = 8,
                    .min = 8,
                    .max = 10,
                    .defaultValue = 8,
                    .isValid = true
                };
        options_.addOption(deepLMR);

        Option kingShieldPenalty = {
                    .name = "kspen",
                    .value = 10,
                    .min = 0,
                    .max = 100,
                    .defaultValue = 10,
                    .isValid = true
                };
        options_.addOption(kingShieldPenalty);

        // [15:49:57] === FINAL RANKING (budget used up; 4000 games) ===
        // [15:49:57]  #  value          Elo vs best   games   score  status
        // [15:49:57]  1  ofpen=15               0.0    3600   51.7%  survivor
        // [15:49:57]  2  ofpen=10     -6.7 +/- 23.4    1400   49.5%  survivor
        // [15:49:57]  3  ofpen=1      -7.9 +/- 23.4    1400   49.3%  survivor
        // [15:49:57]  4  ofpen=5     -20.5 +/- 22.1    1600   47.3%  survivor
        Option openFilePenalty = {
                    .name = "ofpen",
                    .value = 15,
                    .min = 0,
                    .max = 100,
                    .defaultValue = 15,
                    .isValid = true
                };
        options_.addOption(openFilePenalty);
        Option contempt = {
                    .name = "contempt",
                    .value = 0,
                    .min = -100,
                    .max = 100,
                    .defaultValue = 0,
                    .isValid = true
                };
        options_.addOption(contempt);

        Option NMR = {
                    .name = "nmr",
                    .value = 3,
                    .min = 0,
                    .max = 5,
                    .defaultValue = 3,
                    .isValid = true
                };
        // NMR 3 works
        // [04:02:33] === FINAL RANKING (budget used up; 4000 games) ===
        // [04:02:33]  #  value       Elo vs best   games   score  status
        // [04:02:33]  1  nmr=3               0.0    2900   51.5%  survivor
        // [04:02:33]  2  nmr=2     -3.4 +/- 18.8    2600   50.9%  survivor
        // [04:02:33]  3  nmr=4    -14.3 +/- 22.8    1600   48.4%  survivor
        // [04:02:33]  4  nmr=1    -35.1 +/- 31.2     900   45.4%  eliminated
        options_.addOption(NMR);

        // apply the defaults now, so play doesn't depend on whether the GUI sends any setoption
        PushOptions();
    }

    Board& GetBoard(){ return board_; }
    SearchController& GetSearchController(){ return controller_; }

    void onSetOption(const SetOptionCommand& setOptionCommand);


    // clang-format off
    void HandleCommand(const Command& cmd){

        std::visit(Overloaded{
               [this](const UCICommand& c)          { onUCI(c); },
               [this](const GoCommand& c)           { onGo(c); },
               [this](const StopCommand& c)         { onStop(c); },
               [this](const QuitCommand& c)         { onQuit(c); },
               [this](const IsReadyCommand& c)      { onIsReady(c); },
               [this](const PositionCommand& c)     { onPosition(c); },
               [this](const NewGameCommand& c)      { onNewGame(c); },
               [this](const PrintDebugCommand& c)   { onPrintDebug(c); },
               [this](const SetOptionCommand& c)    { onSetOption(c); },
               [this](const EvalCommand& c)         { onEval(c);},
               [this](const BenchCommand& c)        { onBench(c);}
        }, cmd);
    }

    // clang-format on

private:

    Board board_;
    SearchController controller_;
    std::string ID = "OnyxCPP v0.0";
    static void onDepthComplete(SearchInfo& info);

    void onUCI(const UCICommand&) const;
    void onGo(const GoCommand&);
    void onStop(const StopCommand&);
    void onQuit(const QuitCommand&);
    static void onIsReady(const IsReadyCommand&);
    void onPosition(const PositionCommand&);
    void onNewGame(const NewGameCommand&);
    void onPrintDebug(PrintDebugCommand printDebugCommand) const;
    void onEval(EvalCommand evalCommand);
    void onBench(const BenchCommand& benchCommand);

    Options options_{};
    void PushOptions(){ controller_.PushOptions(options_); }
};


#endif //ONYXCPP_CLIBOT_H