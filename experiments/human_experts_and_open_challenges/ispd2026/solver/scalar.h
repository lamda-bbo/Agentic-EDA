#pragma once
#include "core.h"

namespace Constraints {
// Small arithmetic evaluator for periods/delays expressed in terms of
// scalar SDC variables. Never execute the input as a shell or Tcl script.
struct Arithmetic {
    SV expr;
    bool valid=true;
    bool take(char c){
        expr=trim(expr);
        if(expr.empty()||expr.front()!=c)return false;
        expr.remove_prefix(1);return true;
    }
    double factor(){
        if(take('(')){
            double a=plus();
            if(!take(')'))valid=false;
            return a;
        }
        if(take('-'))return -factor();
        if(take('+'))return factor();
        double val=0;
        auto r=from_chars(expr.data(),expr.data()+expr.size(),val);
        if(r.ec!=errc())valid=false;
        else expr.remove_prefix(r.ptr-expr.data());
        return val;
    }
    double product(){
        double v=factor();
        while(valid){
            if(take('*'))v*=factor();
            else if(take('/'))v/=factor();
            else break;
        }
        return v;
    }
    double plus(){
        double v=product();
        while(valid){
            if(take('+'))v+=product();
            else if(take('-'))v-=product();
            else break;
        }
        return v;
    }
};
struct Context {
    unordered_map<string,string> vars;
    deque<string> lines;
    SV expand(SV s){
        if(s.find('$')==SV::npos&&s.find("[expr")==SV::npos)return s;
        string output;
        size_t pos=0;
        for(;;){
            size_t i=s.find('$',pos);
            output+=s.substr(pos,i-pos);
            if(i==SV::npos)break;
            pos=i+1;
            bool braced=pos<s.size()&&s[pos]=='{';
            if(braced)pos++;
            size_t j=pos;
            while(pos<s.size()&&(isalnum((unsigned char)s[pos])||s[pos]=='_'))pos++;
            auto it=vars.find(string(s.substr(j,pos-j)));
            if(braced&&pos<s.size()&&s[pos]=='}')pos++;
            if(it==vars.end())output+=s.substr(i,pos-i);
            else output+=it->second;
        }
        for(;;){
            size_t i=output.rfind("[expr");
            if(i==string::npos)break;
            size_t j=output.find(']',i);
            if(j==string::npos)break;
            SV e=trim(SV(output).substr(i+5,j-i-5));
            if(e.size()>1&&e.front()=='{'&&e.back()=='}')e=e.substr(1,e.size()-2);
            Arithmetic parser{e};
            double result=parser.plus();
            if(!parser.valid||!trim(parser.expr).empty()||!isfinite(result))break;
            output.replace(i,j-i+1,to_string(result));
        }
        lines.push_back(move(output));
        return lines.back();
    }
};
}
