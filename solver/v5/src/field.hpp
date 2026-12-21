// Unilateral density constraint. Potential is zero in unused white
// space. On the rest solve the Poisson equation for excess cell area
// using warm-started red-black projected relaxation. This lets pressure
// propagate through a large uniform clump without artificial filler cells.
struct Field {
    Density mesh;
    vector<double> pot, charge;
    vector<Pt> field;
    vector<double> area;
    double omega=setting("OMEGA",1.65);
    int sweeps=setting("CYCLES",6);
    Field(Circuit&d,double pitch,double rho):mesh(d,pitch,rho){
        auto n=mesh.base.size();
        pot.resize(n);charge.resize(n);field.resize(n);
        area.resize(d.cells.size());
        for(int i:d.logic)area[i]=mesh.volume(d.cells[i]);
    }
    void deposit(Circuit&d){
        auto &m=mesh;
        int w=m.nx+1;
        copy(m.base.begin(),m.base.end(),charge.begin());
        for(int i:d.logic){
            double x,y;
            auto p=charge.data()+m.index(d.cells[i].r,x,y);
            double a=area[i];
            p[0]+=a*(1-x)*(1-y);p[1]+=a*x*(1-y);
            p[w]+=a*(1-x)*y;p[w+1]+=a*x*y;
        }
    }
    void solve(){
        int w=mesh.nx+1,h=mesh.ny+1;
        for(int k=0;k<2*sweeps;k++)
            for(int j=0;j<h;j++)for(int i=(j+k)%2;i<w;i+=2){
                int t=i+j*w;
                double next=(pot[t-(i>0)]+pot[t+(i+1<w)]+pot[t-w*(j>0)]+pot[t+w*(j+1<h)]+charge[t])*.25;
                pot[t]=max(0.,pot[t]+omega*(next-pot[t]));
            }
        for(int j=0;j<h;j++)for(int i=0;i<w;i++){
            int t=i+j*w;
            field[t]={(pot[t+(i+1<w)]-pot[t-(i>0)])*(.5/mesh.dx),
                      (pot[t+w*(j+1<h)]-pot[t-w*(j>0)])*(.5/mesh.dy)};
        }
    }
    void apply(Circuit&d,vector<Pt>&g,double weight){
        deposit(d);solve();
        int w=mesh.nx+1;
        for(int i:d.logic){
            double x,y;
            auto p=field.data()+mesh.index(d.cells[i].r,x,y);
            Pt v=(p[0]*(1-x)+p[1]*x)*(1-y)+(p[w]*(1-x)+p[w+1]*x)*y;
            g[i]+=v*(weight*area[i]);
        }
    }
};
