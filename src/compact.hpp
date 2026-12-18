#pragma once
// Decode to ordinary steps before the normal schema, lease and replay checks.
namespace compact {
J expand(const J& rows,int depth=0){
    check(depth<=3 && rows.is_array() && rows.size()<=64,"Invalid compact program");
    J out=J::array();
    for(auto& row:rows){
        check(row.is_array() && !row.empty() && row[0].is_string(),"Expected opcode array");
        auto op=row[0].get<string>();
        auto arity=[&](size_t n){check(row.size()==n,"Wrong compact operand count");};
        J s;
        if(op=="if"){
            arity(4);
            s={{"action","if"},{"condition",row[1]},{"then",expand(row[2],depth+1)},{"else",expand(row[3],depth+1)}};
        }else if(op=="w" || op=="delay"){
            arity(2);
            s=op=="w"?J{{"action","wait_for"},{"condition",row[1]}}:
                J{{"action","delay"},{"duration_ms",row[1]}};
        }else if(op=="f"){
            arity(1);s={{"action","screenshot"}};
        }else if(op=="g"){
            arity(5);s={{"action","drag"},{"x",row[1]},{"y",row[2]},{"to_x",row[3]},{"to_y",row[4]}};
        }else if(op=="k" || op=="t" || op=="s"){
            arity(4);
            s={{"action",op=="k"?"key":op=="t"?"type_text":"scroll"},
               {op=="k"?"key":op=="t"?"text":"steps",row[1]},{"x",row[2]},{"y",row[3]}};
        }else if(op=="ref"){
            arity(2);s={{"action","activate"},{"ref",row[1]}};
        }else{
            check(op=="c" || op=="d" || op=="r" || op=="m","Unknown compact opcode");
            arity(3);
            s={{"action",op=="d"?"double_click":op=="m"?"move":"click"},{"x",row[1]},{"y",row[2]}};
            if(op=="r")s["button"]="right";
        }
        out.push_back(move(s));
    }
    return out;
}
J decode(J args){
    check(args.contains("steps")!=args.contains("a"),"Supply steps or a");
    if(args.contains("a")){
        args["steps"]=expand(args.at("a"));
        args.erase("a");
        if(!args.contains("response"))args["response"]="compact";
    }
    return args;
}
void summarize(J& summary,J& log,const string& mode,bool failed){
    if(failed || mode=="debug"){summary["steps"]=move(log);return;}
    summary["n"]=log.size();
    J evidence=J::array();
    for(auto& entry:log){
        J item={{"index",entry["index"]}};
        for(auto k:{"condition","verification","require","frame","screenshot"})
            if(entry.contains(k))item[k]=move(entry[k]);
        if(mode=="compact")item["action"]=entry["action"];
        if(item.size()>1)evidence.push_back(move(item));
    }
    if(!evidence.empty())summary["steps"]=move(evidence);
}
}
