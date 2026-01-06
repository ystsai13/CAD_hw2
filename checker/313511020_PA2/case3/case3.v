module case3 (IN1, IN2, IN3, IN4, IN5, OUT1, OUT2);
	input IN1, IN2, IN3, IN4, IN5;/*I hate STA*/
	/*I hate STA*/output OUT1, OUT2;// I hate STA;
	wire /*I hate STA*/net8,n9,/*//I hate comment*/ n10, n11,/*//I hate comment*/ n12;
    // I hate STA;
	/*//I hate comment*/NOR2X1 INST8 (/*I hate STA*/.A1(net8),/*//I hate comment*/ .A2(n9), .ZN(OUT2));
	NOR2X1 INST9 (.A1(IN2), ./*I hate STA*/A2(IN5), .ZN(n9));// I hate STA;
	INVX1/*I hate STA*/ INST10 (.I(n10/*//I hate comment*/), .ZN(net8)); /*//I hate comment*/
	NANDX1 INST11/*I hate STA*/ (.A1(n11), .A2(n12), .ZN(OUT1));// I hate STA;
	    /*
    I hate STA
    // I hate comment
    
    */NANDX1 INST12 (.A1(IN2/*//I hate comment*/), .A2/*I hate STA*/(n10), .ZN(n12));
    /*
    I hate STA
    // I hate comment
    */
	/*I hate STA*/NANDX1 INST13 /*I hate STA*/(.A1(IN4), .A2(IN3), .    /*
    I hate STA
    // I hate comment
    
    */ZN(n10));
	NANDX1 INST14 (.A1/*//I hate comment*/(IN1), .A2(IN3),    /*
    I hate STA
    // I hate comment
    
    */ /*//I hate comment*/.ZN(n11));/*I hate STA*/
endmodule