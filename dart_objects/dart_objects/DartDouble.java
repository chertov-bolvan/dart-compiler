package dart_objects;

public class DartDouble extends DartNum {

    private final double value;

    DartDouble(double value) {
        this.value = value;
    }


    @Override
    public DartDouble toDouble() {
        return this;
    }

    @Override
    public DartString dartToString() {
        return new DartString(Double.toString(value));
    }




    @Override
    double doubleValue() {
        return value;
    }
}
