#define main mcp_main
#include "../src/main.cpp"
#undef main
#include <cassert>

// No window, desktop switch, foreground activation or global input.
struct FakeRange {
    bool collapsed=false;
    int count=1;
    HRESULT MoveEndpointByRange(TextPatternRangeEndpoint start,FakeRange* source,TextPatternRangeEndpoint end){
        assert(start==TextPatternRangeEndpoint_Start && source==this && end==TextPatternRangeEndpoint_End);
        collapsed=true;
        return S_OK;
    }
    HRESULT MoveEndpointByUnit(TextPatternRangeEndpoint start,TextUnit unit,int delta,int* moved){
        assert(collapsed && start==TextPatternRangeEndpoint_Start && unit==TextUnit_Character && delta==-1);
        *moved=-count;
        return S_OK;
    }
};
int main(){
    FakeRange range;
    lastCharacter(&range);
    range.count=0;
    bool empty=false;
    try{lastCharacter(&range);}catch(const runtime_error&){empty=true;}
    assert(empty);
    J frame={{"backend","print"}};
    reportCloak(frame,true);
    assert(frame.at("cloaked")==true && frame.at("frame_may_be_stale")==true);
    assert(frame.contains("capture_warning") && frame.at("backend")=="print");
    J visible=J::object();
    reportCloak(visible,false);
    assert(visible.at("cloaked")==false && !visible.contains("capture_warning"));

    Elements t;
    t.document="Fallback label";
    bool failed=false;
    try{documentStamp(t);}catch(const runtime_error&){failed=true;}
    assert(failed);
    t.documentAvailable=true;
    t.document.clear();
    auto blank=documentStamp(t);
    assert(blank==documentStamp(t));
    t.document=u8"消息一";
    auto previous=documentStamp(t);
    assert(previous!=blank && previous.find(t.document)==string::npos);
    t.document+=u8"\n消息二";
    assert(documentStamp(t)!=previous);
    target.pid=12;
    t.document=u8"消息一";
    assert(documentStamp(t)!=previous);

    assert(deltaCondition("document_changed") && !deltaCondition("document_contains"));
    assert(!visualCondition("document_changed") && !visualCondition("document_contains"));
    plans::conditionCheck({{"condition","document_changed"},{"baseline",previous}});
    plans::conditionCheck({{"condition","document_contains"},{"contains",u8"消息"}});
    failed=false;
    try{plans::conditionCheck({{"condition","document_contains"},{"contains",""}});}
    catch(const runtime_error&){failed=true;}
    assert(failed);
    auto tools=toolsList().at("tools");
    int schemas=0;
    for(auto& tool:tools){
        J props=tool.at("inputSchema").at("properties");
        if(tool.at("name")=="invoke_element"){
            assert(props.contains("contains"));
            auto choices=props.at("action").at("enum").get<set<string>>();
            assert(choices.count("scroll_document_end") && choices.count("scroll_text_into_view"));
        }
        if(props.contains("verify"))props=props.at("verify").at("properties").get<J>();
        if(!props.contains("condition"))continue;
        auto values=props.at("condition").at("enum").get<set<string>>();
        assert(values.count("document_contains") && values.count("document_changed"));
        ++schemas;
    }
    assert(schemas>=2);
    puts("PASS cloaked metadata, UIA document digests, predicates and tool schemas");
}
