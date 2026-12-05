//
// Created by jacks on 08/02/2026.
//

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

        Option openFilePenalty = {
                    .name = "ofpen",
                    .value = 5,
                    .min = 0,
                    .max = 100,
                    .defaultValue = 5,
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
        Option passedPawnBonus = {
                    .name = "passedpawnbonus",
                    .value = 12,
                    .min = -20,
                    .max = 20,
                    .defaultValue = 12,
                    .isValid = true
        };
        options_.addOption(passedPawnBonus);
    }

    Board& GetBoard(){ return board_; }


    void onSetOption(const SetOptionCommand& setOptionCommand);


    void onExplain(ExplainCommand explainCommand);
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
                    [this](const ExplainCommand& c)      { onExplain(c);}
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

    Options options_{};
    void PushOptions(){ controller_.PushOptions(options_); }
};


#endif //ONYXCPP_CLIBOT_H