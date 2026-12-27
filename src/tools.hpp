#pragma once
J objectSpec(J props,J required=J::array()){
    return {{"type","object"},{"properties",move(props)},{"required",move(required)},{"additionalProperties",false}};
}
#include "policy.hpp"
J speedSpec(){return {{"type","string"},{"enum",{"smooth","fast","instant"}}};}
J toolsList(){
    J n={{"type","integer"},{"minimum",0}},num={{"type","integer"}},b={{"type","boolean"}},s={{"type","string"}};
    auto choice=[](initializer_list<string> values){return J{{"type","string"},{"enum",vector<string>(values)}};};
    J filter={{"name",s},{"contains",s},{"automation_id",s},{"control_type",s},{"control_type_id",n},
        {"enabled",b},{"offset",n},{"limit",n},{"max_nodes",n}};
    J region={{"type","object"},{"properties",{{"x",n},{"y",n},{"width",n},{"height",n}}},
              {"required",{"x","y","width","height"}},{"additionalProperties",false}};
    J wait=filter;
    wait["condition"]={{"type","string"},{"enum",plans::conditions}};
    for(auto key:{"timeout_ms","interval_ms","stable_ms","pid","min_changes","tolerance"})wait[key]=n;
    for(auto key:{"title","baseline","template_id","language"})wait[key]=s;
    wait["backend"]=choice({"auto","wgc","print"});
    wait["adaptive"]=b;
    wait["region"]=region;
    J test=objectSpec(wait,{"condition"});
    J tools=J::array();
    auto add=[&](string name,string desc,J args=J::object(),J required=J::array(),bool mutation=false){
        if(mutation){
            args["state_id"]=s;
            args["verify"]=test;
            if(name=="pointer" || name=="scroll" || name=="drag")args["speed"]=speedSpec();
            args["request_id"]={{"type","string"},{"description","Unique per-agent retry key. Reuse only for the same request."}};
        }
        tools.push_back(tool(name,desc,args,required));
    };
    add("windows","Visible top-level windows including minimized targets, process paths, DPI and client origin.");
    add("list_apps","Installed apps from shell:AppsFolder. Counts cover launches by this server only.",{{"query",s}});
    add("launch_app","Launch a listed app ID or absolute EXE. The app may activate itself.",{{"app",s}},{"app"},true);
    add("bind","Bind hwnd/pid. Zero both to release. Default background. auto prefers UIA on element clicks. Explicit pseudo_focus sends temporary focus notifications. remember_mode caches an explicit preference for this executable/class in this server.",
        {{"hwnd",n},{"pid",n},{"color",s},{"task",s},{"mirror",choice({"hidden","preview","window","pip"})},{"slot",n},{"mirror_backend",choice({"auto","print"})},{"queue_ms",n},{"priority",n},{"tray",b},{"speed",speedSpec()},
        {"background_policy",choice({"compatible","strict"})},{"input_mode",choice({"background","auto","pseudo_focus","accessibility"})},{"remember_mode",b}},{"hwnd","pid"});
    add("probe_capabilities","Read-only per-window adapter, accessibility and input risk report. Optional visual_search checks only Weixin search hints.",{{"max_nodes",n},{"visual_search",b}});
    add("status","Check binding and input diagnostics including GUI focus HWNDs, effective route and foreground alert.");
    add("window_action","Background window management. Maximize fits work area. Close requires explicit confirmation.",
        {{"action",choice({"inspect","restore","minimize","maximize","move","resize","close"})},
         {"x",num},{"y",num},{"width",n},{"height",n},{"confirm",b}},{"action"},true);
    add("get_related_windows","List owned dialogs, popups and menus. Rebind separately to operate.");
    J capture={{"region",region},{"max_width",n},{"backend",choice({"auto","wgc","print"})},{"metadata",b},
        {"redact_passwords",b},{"max_nodes",n}};
    add("screenshot","Capture client PNG. Default auto uses WGC then PrintWindow. Cloaked frames may be stale and append warning metadata. metadata adds origin/scale and state_id.",capture);
    for(auto key:{"include_ui_tree","include_screenshot","include_text","include_related"})capture[key]=b;
    add("get_window_state","Observe layout, focus, text, PNG and optional associated windows. Use returned state_id for actions.",capture);
    add("get_ui_tree","UIA control tree with element_id and state_id. include_text provides document_text and document_id even when pixels freeze, if supported. Max 500 nodes.",{{"max_nodes",n},{"include_text",b},{"compact",b}});
    add("find_element","Find UIA elements by name, automation ID, localized type or numeric control_type_id.",filter);
    J element={{"element_id",n},{"state_id",s}};
    J required={"element_id","state_id"};
    auto text=element;
    text["selection_only"]=b;
    add("get_text","Read text or selection from a non-password element.",text,required);
    auto set=element;
    set["value"]=s;
    set["expected_value"]=s;
    add("set_value","Replace editable value. Strict and locally revalidated writes require expected_value matching the complete old text.",set,{"element_id","state_id","value"},true);
    element["action"]=choice({"invoke","toggle","select","expand","collapse","add_to_selection","remove_from_selection","scroll_into_view","scroll_document_end","scroll_text_into_view"});
    element["contains"]=s;
    add("invoke_element","Invoke an observed UIA element. For a Document, explicitly scroll_document_end or scroll_text_into_view with contains (last exact match). This may change scroll position. Re-read the tree.",element,required,true);
    add("perform_secondary_action","Run an explicit secondary UIA pattern.",element,{"element_id","state_id","action"},true);
    J xy={{"x",n},{"y",n}}, coords={"x","y"};
    auto ptr=xy;
    ptr["element_id"]=n;ptr["click"]=b;ptr["button"]=choice({"left","right","middle"});
    ptr["action"]=choice({"preview","move","hover","click","double_click","down","up"});
    ptr["click_count"]={{"type","integer"},{"minimum",1},{"maximum",5}};
    add("pointer","Client pixels. Default preview. Explicit down auto-releases after five seconds idle.",ptr,J::array(),true);
    auto drag=xy;
    drag["to_x"]=drag["to_y"]=drag["steps"]=n;
    drag["path"]={{"type","array"},{"maxItems",99},{"items",{{"type","object"},{"properties",xy},{"required",coords},{"additionalProperties",false}}}};
    add("drag","Left drag via optional client waypoints or steps (1-100).",drag,{"x","y","to_x","to_y"},true);
    auto scroll=xy;scroll["steps"]=num;scroll["axis"]=choice({"vertical","horizontal"});
    add("scroll","Wheel at client pixels. Positive steps up or right, 1-100 per direction.",scroll,{"x","y","steps"},true);
    xy["key"]=s;
    add("key","Single key, F1-F12, native Edit Ctrl+A/Z/C/X/V (private clipboard), or matching enabled native menu accelerator. No global input.",xy,{"x","y","key"},true);
    xy.erase("key");xy["text"]=s;
    xy["qq_chat"]=s;
    add("type_text","Post Unicode characters. For QQ pass qq_chat=exact visible conversation title and a point inside its focused empty editor to write and verify a single-line draft only.",xy,{"x","y","text"},true);
    auto endpoint=objectSpec({{"automation_id",s},{"name",s}});
    add("chat_control","One authorized background action per request. QQ: search(query), switch(query,result_name,title), draft(title,text), send(title,text,confirm=true). Match complete result name, header and draft. Other apps require exact UIA selectors. Never replay an uncertain send.",
        {{"action",choice({"search","switch","draft","send"})},{"query",s},{"result_name",s},{"title",s},
         {"text",s},{"expected_draft",s},{"confirm",b},{"search_selector",endpoint},
         {"result_selector",endpoint},{"editor_selector",endpoint},{"header_selector",endpoint},{"send_selector",endpoint}},
        {"request_id","action"},true);
    add("wait_for","Event-driven wait with polling fallback. For UIA Documents use document_contains with contains or document_changed with optional document_id as baseline. Visual baselines come from inspect_frame.frame_id. motion counts visual changes. animation_finished requires motion then stability.",wait,{"condition"});
    J point=objectSpec({{"x",n},{"y",n}},{"x","y"});
    J vision={{"region",region},{"backend",wait["backend"]},{"max_width",n},{"since",s},{"include_image",b},{"auto_delta",b},{"watch",b},
        {"save_template",b},{"template_id",s},{"tolerance",n},{"ocr",b},{"language",s},
        {"points",{{"type","array"},{"items",point},{"maxItems",256}}}};
    add("inspect_frame","Masked local frame analysis. auto_delta with include_image tracks delivered frames. watch starts/stops adaptive idle WGC processing for this region. since=last frame_id returns changed tile bounds and optional PNG delta. Sample RGB points in client pixels. Save a <=512px template or match its ID. OCR uses installed language packs.",vision);
    add("run_policy","Bound WGC loop. Flat RGB prototypes in points order. action 0 stops, 1..N indexes actions. Optional after limits an example to that posted action count. initial is unconditional. settle_ms skips a known animation lead-in after each input. Use max_actions=0 and empty actions to observe only. Unknown or unchanged samples wait. Never replay on error.",
        policy::schema(point,region),{"request_id","region","points","examples","actions","max_actions"});
    add("performance","Lane timings, request/reply bytes, queue, idle perception and frame counters. No model or network timings.");
    vision.erase("include_image");vision.erase("auto_delta");vision.erase("watch");
    auto step=vision;
    for(auto key:{"x","y","to_x","to_y"})step[key]=n;
    for(auto key:{"key","text","value","contains"})step[key]=s;
    step["action"]={{"type","string"},{"enum",plans::actions}};
    step["axis"]=scroll["axis"];
    step["button"]=ptr["button"];
    step["pattern"]=element["action"];
    step["steps"]=num;
    step["duration_ms"]=n;
    step["expected_value"]=s;
    step["qq_chat"]=s;
    step["ref"]=n;
    step["selector"]=objectSpec(filter);
    step["require"]=step["verify"]=step["condition"]=test;
    step["retries"]={{"type","integer"},{"minimum",0},{"maximum",3}};
    step["then"]=step["else"]={{"type","array"},{"items",{{"type","object"}}},{"maxItems",64},
        {"description","Same step objects, at most 3 nested ifs. Only conditions retry."}};
    add("execute_plan","Use steps OR a: [[k,key,x,y],[c,x,y],[w,condition],[if,condition,thenRows,elseRows],[ref,id],[f]]. Quote opcodes. One bound window, 1-64 ordered steps, no focus or rebind. Use action=if/wait_for with nested condition object, require before input, verify after. activate prefers UIA by unique selector. Only final screenshot returns an image. Stop on error, never replay a partial plan.",
        {{"request_id",s},{"speed",speedSpec()},{"state_id",s},
         {"timeout_ms",{{"type","integer"},{"minimum",1},{"maximum",60000}}},
         {"response",choice({"minimal","compact","debug"})},
         {"a",{{"type","array"},{"items",{{"type","array"},{"items",J::object()}}},{"maxItems",64}}},
         {"steps",{{"type","array"},{"items",objectSpec(step,{"action"})},{"maxItems",64},{"minItems",1}}}},
        {"request_id"});
    add("pause","Pause this binding or all running servers in this desktop session.",{{"all",b}});
    add("resume","Resume this binding or clear the global pause. Independent user protection remains.",{{"all",b}});
    add("capture_audio","Only with explicit permission: record bound process tree playback for 100-10000 ms as WAV. Never microphone or whole desktop.",
        {{"duration_ms",n},{"confirm",b}},{"duration_ms","confirm"});
    add("create_desktop","Create an independent Windows desktop on a fresh agent. Never switches the physical desktop. Same account, not a security boundary.");
    add("desktop_launch","Launch fixture, edge, chrome or an enrolled app. Browsers request guest + sync off. Choose demo=true for the local counter or specify an authorized URL. Profiles are temporary unless keep_profile.",{{"app",s},{"confirm",b},{"demo",b},{"url",s},{"keep_profile",b}},{"app","confirm"});
    add("close_desktop","End all private job processes including unsaved work. Requires explicit permission.",{{"confirm",b}},{"confirm"});
    add("mirror_status","Read private mirror mode, capture rate, frame availability, takeover and input counters.");
    add("set_mirror","Display only this isolated binding. Takeover can only be started in the native UI.",
        {{"mode",choice({"hidden","preview","window","pip"})},{"slot",n},{"topmost",b},{"click_through",b}},{"mode"});
    add("open_panel","Open the authenticated local control panel in your browser.");
    add("get_profiles","Read version-specific local app statistics, not text or window titles.");
    add("smart_action","Use unique selector, profile and preconditions for one mutation. Never replay a partial action.",
        {{"selector",objectSpec(filter)},{"intent",choice({"click","fill"})},{"value",s},{"expected_value",s},{"preview",b},{"require",test}},{"selector","intent","request_id"},true);
    add("watch_window","Subscribe to title, dialogs and accessibility hints. Optional tree and masked region frame sampling.",
        {{"frames",b},{"elements",b},{"rgb",s},{"tolerance",n},{"region",region},{"backend",wait["backend"]},{"interval_ms",n}});
    add("next_event","Wait locally and consume one change.",{{"timeout_ms",n}});
    add("get_changes","Drain up to 128 pending changes and report dropped count.");
    add("stop_watch","Unsubscribe from the current watch.");
    add("list_operations","Bounded persistent action receipts for this agent.",{{"limit",n}});
    for(string name:{"get_operation_status","cancel_task"})add(name,"Inspect a receipt or cancel a matching in-flight operation. Never undoes actions.",{{"operation_id",s}},{"operation_id"});
    add("start_recording","Only with explicit user consent. Capture up to 64 in-client left click positions, never keys.",{{"confirm",b}},{"confirm"});
    add("recording_preview","Preview recorded clicks locally.");
    add("stop_recording","Stop and return editable steps. Does not execute or save.");
    add("list_workflows","List user-saved workflow templates.");
    add("save_workflow","Save a named sequence for the current app version and geometry. Parameterize text as dollar-brace names.",
        {{"name",s},{"steps",{{"type","array"},{"items",objectSpec(step,{"action"})}}},{"confirm",b}},{"name","steps","confirm"});
    add("delete_workflow","Delete a saved local template.",{{"name",s},{"confirm",b}},{"name","confirm"});
    for(string name:{"run_workflow","resume_task"}){
        J spec={{"name",s},{"request_id",s},{"confirm",b},{"preview",b},{"parameters",{{"type","object"},{"additionalProperties",s}}}};
        J req=J::array({"name","request_id"});if(name=="resume_task"){spec["operation_id"]=s;req.push_back("operation_id");}
        add(name,"Preview or run a confirmed guarded template. Resume only a matching paused checkpoint with explicit next precondition.",spec,req);
    }
    add("browser_tabs","List tabs explicitly paired to this lane through the extension.");
    add("browser_action","Read, click, fill or wait for a unique CSS selector in a user-paired tab. Only ordinary form fields.",
        {{"tab",s},{"action",choice({"read","table","click","fill","wait"})},{"selector",s},{"expected_value",s},{"value",s},{"timeout_ms",n},{"request_id",s}},{"tab","action","selector","request_id"});
    add("visual_state","Local masked region classifier and progress estimate. Confirm before learning a named icon or state.",
        {{"mode",choice({"classify","learn","forget","progress"})},{"region",region},{"label",s},{"rgb",s},{"confirm",b},{"backend",wait["backend"]},{"tolerance",n}},{"mode","region"});
    add("list_agents","List bound agents and resource usage for this server.");
    return J{{"tools",move(tools)}};
}

const J& policySchema(){
    static const J spec=[](){
        auto list=toolsList();
        for(auto& t:list.at("tools"))if(t.at("name")=="run_policy")return J(t.at("inputSchema"));
        throw runtime_error("Policy schema unavailable");
    }();
    return spec;
}
const J& planSchema(){
    static const J schema=[](){
        auto list=toolsList();
        for(auto& t:list.at("tools"))if(t.at("name")=="execute_plan")return J(t.at("inputSchema"));
        throw runtime_error("Plan schema unavailable");
    }();
    return schema;
}
