package dart_objects;

public class DartObject {

    private Object obj = this;

    public DartObject() {}

    public DartObject(DartObject other) {
        this.obj = other;
    }

    public DartObject getObject() {
        return this;
    }


    public DartString dartToString() {
        return new DartString("Instance of '" + getClass().getSimpleName() + "'");
    }


    public DartInt dartHashCode() {
        return new DartInt(this.hashCode());
    }

    //операторы
    // я дединсайд я мертв внутри
    public DartBool equal(DartObject other) {
        return new DartBool(this.equals(other));
    }
}
